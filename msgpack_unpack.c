#include "php.h"
#include "php_ini.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_interfaces.h"
#include "ext/standard/php_incomplete_class.h"

#if PHP_VERSION_ID >= 80100
#include "Zend/zend_enum.h"
#endif

#include "php_msgpack.h"
#include "msgpack_pack.h"
#include "msgpack_unpack.h"
#include "msgpack_errors.h"

#define VAR_ENTRIES_MAX 1024

#if PHP_VERSION_ID < 70400
# define zval_try_get_string zval_get_string
#endif

typedef struct var_entries {
    zend_long used_slots;
    struct var_entries *next;
    zval data[VAR_ENTRIES_MAX];
} var_entries;

#define MSGPACK_UNSERIALIZE_ALLOC_STACK(_unpack)                 \
    if (UNEXPECTED(_unpack->deps == 0)) {                        \
        *obj = _unpack->retval;                                  \
    } else {                                                     \
        *obj = msgpack_stack_push(&_unpack->var_hash);            \
    }

#define MSGPACK_UNSERIALIZE_ALLOC_VALUE(_unpack)                 \
    if (UNEXPECTED(_unpack->deps <= 0)) {                        \
        *obj = _unpack->retval;                                  \
    } else {                                                     \
        *obj = msgpack_var_push(&_unpack->var_hash);              \
    }

#define MSGPACK_UNSERIALIZE_DEC_DEP(_unpack)                     \
    _unpack->stack[_unpack->deps-1]--;                           \
    if (_unpack->stack[_unpack->deps-1] == 0) {                  \
        _unpack->deps--;                                         \
    }

#define MSGPACK_UNSERIALIZE_FINISH_ITEM(_unpack, _v1, _v2)       \
    if ((_v2) && MSGPACK_IS_STACK_VALUE((_v2))) {                \
        msgpack_stack_pop(&_unpack->var_hash, (_v2));             \
    }                                                            \
    if ((_v1) && MSGPACK_IS_STACK_VALUE((_v1))) {                \
        msgpack_stack_pop(&_unpack->var_hash, (_v1));             \
    }                                                            \
    MSGPACK_UNSERIALIZE_DEC_DEP(_unpack);

#define MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(_unpack, _key, _val) \
    msgpack_var_drop(&_unpack->var_hash, _val);                  \
    msgpack_var_drop(&_unpack->var_hash, _key);                  \
    MSGPACK_UNSERIALIZE_DEC_DEP(_unpack);

#define UNSET_MAGIC_METHODS(_ce)                                 \
    __get = _ce->__get;                                          \
    _ce->__get = NULL;                                           \
    __set = _ce->__set;                                          \
    _ce->__set = NULL;                                           \

#define RESET_MAGIC_METHODS(_ce)                                 \
    ce->__set = __set;                                           \
    ce->__get = __get;                                           \

/*
 * Scalars and strings are pushed to the stack and moved into their container.
 * Containers live in a var_hash slot, so that they can be referred to later:
 * the slot owns a reference until msgpack_unserialize_var_destroy(), whatever
 * else stores the container has to add its own.
 */
#define MSGPACK_IS_STACK_VALUE(_v)   (Z_TYPE_P((zval *)(_v)) < IS_ARRAY)

#define MSGPACK_VALIDATE_INPUT_DATA_LENGTH(data, len, eof) \
    ((data) + (len) <= (eof))
#define MSGPACK_VALIDATE_INPUT(user, data, len) \
    if ((len && !data) || !MSGPACK_VALIDATE_INPUT_DATA_LENGTH(data, len, (user)->eof)) { \
        return MSGPACK_UNPACK_PARSE_ERROR; \
    }

static zval *msgpack_var_push(msgpack_var_hash *var_hashx) /* {{{ */ {
    var_entries *var_hash, *prev = NULL;

    if (!var_hashx) {
        return NULL;
    }

    var_hash = var_hashx->last;

    while (var_hash && var_hash->used_slots == VAR_ENTRIES_MAX) {
        prev = var_hash;
        var_hash = var_hash->next;
    }

    if (!var_hash) {
        var_hash = emalloc(sizeof(var_entries));
        var_hash->used_slots = 0;
        var_hash->next = 0;

        if (!var_hashx->first) {
            var_hashx->first = var_hash;
        } else {
            prev->next = var_hash;
        }
        var_hashx->last = var_hash;
    }

    return &var_hash->data[var_hash->used_slots++];
}
/* }}} */

static zval *msgpack_var_access(msgpack_var_hash *var_hashx, zend_long id) /* {{{ */ {
    var_entries *var_hash = var_hashx->first;

    while (id > VAR_ENTRIES_MAX && var_hash && var_hash->used_slots == VAR_ENTRIES_MAX) {
        var_hash = var_hash->next;
        id -= VAR_ENTRIES_MAX;
    }

    if (!var_hash) {
        return NULL;
    }

    if (id > 0 && id <= var_hash->used_slots) {
        return &var_hash->data[id - 1];
    }

    return NULL;
}
/* }}} */

static zval *msgpack_stack_push(msgpack_var_hash *var_hashx) /* {{{ */ {
    var_entries *var_hash, *prev = NULL;

    if (!var_hashx) {
        return NULL;
    }

    var_hash = var_hashx->first_dtor;

    while (var_hash && var_hash->used_slots == VAR_ENTRIES_MAX) {
        prev = var_hash;
        var_hash = var_hash->next;
    }

    if (!var_hash) {
        var_hash = emalloc(sizeof(var_entries));
        var_hash->used_slots = 0;
        var_hash->next = 0;

        if (!var_hashx->first_dtor) {
            var_hashx->first_dtor = var_hash;
        } else {
            prev->next = var_hash;
        }
    }

    return &var_hash->data[var_hash->used_slots++];
}
/* }}} */

static void msgpack_stack_pop(msgpack_var_hash *var_hashx, zval *v) /* {{{ */ {
    var_entries *var_hash = var_hashx->first_dtor;

    while (var_hash && var_hash->next && var_hash->next->used_slots) {
        var_hash = var_hash->next;
    }

    /* anything else than the top-most value lives in a var_hash slot */
    if (var_hash && var_hash->used_slots && &var_hash->data[var_hash->used_slots - 1] == v) {
        var_hash->used_slots--;
        ZVAL_UNDEF(v);
    }
}
/* }}} */

static inline void msgpack_var_drop(msgpack_var_hash *var_hashx, zval *v) /* {{{ */ {
    zval_ptr_dtor(v);
    ZVAL_NULL(v);
    msgpack_stack_pop(var_hashx, v);
}
/* }}} */

static inline zval *update_property(const zend_class_entry *ce, HashTable *props, zend_string *mangled, zval *val) {
    const char *class_name, *prop_name;
    size_t prop_len;
    zval *new_val;
    zend_string *unmangled, *new_key;
    zend_property_info *existing_propinfo;

    if (SUCCESS != zend_unmangle_property_name_ex(mangled, &class_name, &prop_name, &prop_len)) {
        return NULL;
    }

    unmangled = zend_string_init(prop_name, prop_len, 0);
    existing_propinfo = zend_hash_find_ptr(&ce->properties_info, unmangled);

    if ((class_name == NULL || !strcmp(class_name, "*") || !strcasecmp(class_name, ZSTR_VAL(ce->name)))
            && (existing_propinfo != NULL)
            && (existing_propinfo->flags & ZEND_ACC_PPP_MASK)) {
        if (existing_propinfo->flags & ZEND_ACC_PROTECTED) {
            new_key = zend_mangle_property_name(
                "*", 1, ZSTR_VAL(unmangled), ZSTR_LEN(unmangled), 0);
        } else if (existing_propinfo->flags & ZEND_ACC_PRIVATE) {
            if (class_name != NULL && strcmp(class_name, "*") != 0) {
                new_key = zend_mangle_property_name(
                    class_name, strlen(class_name),
                        ZSTR_VAL(unmangled), ZSTR_LEN(unmangled),
                        0);
            } else {
                new_key = zend_mangle_property_name(
                    ZSTR_VAL(existing_propinfo->ce->name), ZSTR_LEN(existing_propinfo->ce->name),
                    ZSTR_VAL(unmangled), ZSTR_LEN(unmangled),
                    0);
            }
        } else {
            ZEND_ASSERT(existing_propinfo->flags & ZEND_ACC_PUBLIC);
            new_key = unmangled;
        }
    } else {
        new_key = mangled;
    }

    Z_TRY_ADDREF_P(val);
    new_val = zend_hash_update_ind(props, new_key, val);

    if (new_key != unmangled) {
        zend_string_release(unmangled);
    }
    if (new_key != mangled) {
        zend_string_release(new_key);
    }

    return new_val;
}

/* since PHP 7.2 names of properties have to be strings, the engine relies on that */
static inline zval *update_property_index(HashTable *props, zend_long index, zval *val) {
#if PHP_VERSION_ID < 70200
    return zend_hash_index_update(props, index, val);
#else
    zend_string *name = zend_long_to_str(index);
    zval *new_val = zend_hash_update_ind(props, name, val);

    zend_string_release(name);

    return new_val;
#endif
}

static zend_class_entry* msgpack_unserialize_class(zval **container, zend_string *class_name, zend_bool init_class) /* {{{ */ {
    zend_class_entry *ce;
    int func_call_status;
    zend_bool incomplete_class = 0;
    zval user_func, retval, args[1], *container_val, container_tmp, *val;
    zend_string *str_key;

    container_val = Z_ISREF_P(*container) ? Z_REFVAL_P(*container) : *container;
    ZVAL_UNDEF(&container_tmp);

    ZEND_ASSERT(class_name);
    do {
        /* Try to find class directly */
        ce = zend_lookup_class(class_name);
        if (ce != NULL) {
            break;
        }

        /* Check for unserialize callback */
#if PHP_VERSION_ID >= 80600
        /* php 8.6 turned the unserialize_callback_func global into a zend_string* */
        if ((PG(unserialize_callback_func) == NULL) ||
            (ZSTR_LEN(PG(unserialize_callback_func)) == 0)) {
#else
        if ((PG(unserialize_callback_func) == NULL) ||
            (PG(unserialize_callback_func)[0] == '\0')) {
#endif
            incomplete_class = 1;
            ce = PHP_IC_ENTRY;
            break;
        }

        /* Call unserialize callback */
#if PHP_VERSION_ID >= 80600
        ZVAL_STR(&user_func, zend_string_dup(PG(unserialize_callback_func), false));
#else
        ZVAL_STRING(&user_func, PG(unserialize_callback_func));
#endif
        ZVAL_STR(&args[0], class_name);

        func_call_status = call_user_function(CG(function_table), NULL, &user_func, &retval, 1, args);
        zval_ptr_dtor(&user_func);
        zval_ptr_dtor(&retval);
        if (func_call_status != SUCCESS) {
            MSGPACK_WARNING("[msgpack] (%s) defined (%s) but not found",
                            __FUNCTION__, ZSTR_VAL(class_name));

            incomplete_class = 1;
            ce = PHP_IC_ENTRY;
            break;
        }

        if ((ce = zend_lookup_class(class_name)) == NULL) {
            MSGPACK_WARNING("[msgpack] (%s) Function %s() hasn't defined "
                            "the class it was called for",
                            __FUNCTION__, ZSTR_VAL(class_name));

            incomplete_class = 1;
            ce = PHP_IC_ENTRY;
        }
    }
    while(0);

    if (EG(exception)) {
        MSGPACK_WARNING("[msgpack] (%s) Exception error", __FUNCTION__);
        return NULL;
    }

#if PHP_VERSION_ID >= 80100
    if (ce->ce_flags & ZEND_ACC_NOT_SERIALIZABLE) {
#else
    if (ce->unserialize == zend_class_unserialize_deny) {
#endif
        zend_throw_exception_ex(NULL, 0, "Unserialization of '%s' is not allowed", ZSTR_VAL(ce->name));
        return NULL;
    }

    if (init_class || incomplete_class) {
        ZVAL_COPY_VALUE(&container_tmp, container_val);
        ZVAL_NULL(container_val);
        if (object_init_ex(container_val, ce) != SUCCESS) {
            zval_ptr_dtor(&container_tmp);
            return NULL;
        }

        if (Z_TYPE(container_tmp) == IS_ARRAY) {
            HashTable *props = Z_OBJPROP_P(container_val);
            ZEND_HASH_FOREACH_STR_KEY_VAL(HASH_OF(&container_tmp), str_key, val)
            {
                if (str_key) {
                    update_property(ce, props, str_key, val);
                }
            }
            ZEND_HASH_FOREACH_END();
        }
    }

    /* store incomplete class name */
    if (incomplete_class) {
#if PHP_VERSION_ID < 80000
        php_store_class_name(container_val, ZSTR_VAL(class_name), ZSTR_LEN(class_name));
#else
        php_store_class_name(container_val, class_name);
#endif
    }

    /* last, because a destructor might access the new object */
    zval_ptr_dtor(&container_tmp);

    return ce;
}
/* }}} */

static zend_string *msgpack_unserialize_key(zval *key) /* {{{ */ {
    zval tmp;
    zend_string *str;

    ZVAL_DEREF(key);
    ZVAL_COPY(&tmp, key);
    str = zval_try_get_string(&tmp);
    zval_ptr_dtor(&tmp);

    if (!str && EG(exception)) {
        zend_object_release(EG(exception));
        EG(exception) = NULL;
    }

    return str;
}
/* }}} */

static void msgpack_unserialize_wakeup(zval *object) /* {{{ */ {
    if (Z_TYPE_P(object) == IS_OBJECT &&
            Z_OBJCE_P(object) != PHP_IC_ENTRY &&
            zend_hash_str_exists(&Z_OBJCE_P(object)->function_table, "__wakeup", sizeof("__wakeup") - 1)) {
        zval wakeup, r, obj;
        /* it might be replaced meanwhile, if there's a reference to it */
        ZVAL_COPY(&obj, object);
        ZVAL_STRING(&wakeup, "__wakeup");
        call_user_function(CG(function_table), &obj, &wakeup, &r, 0, NULL);
        zval_ptr_dtor(&r);
        zval_ptr_dtor(&wakeup);
        zval_ptr_dtor(&obj);
    }
}
/* }}} */

void msgpack_unserialize_var_init(msgpack_var_hash *var_hashx) /* {{{ */ {
    var_hashx->first = var_hashx->last = NULL;
    var_hashx->first_dtor = NULL;
}
/* }}} */

void msgpack_unserialize_var_destroy(msgpack_var_hash *var_hashx) /* {{{ */ {
    zend_long i;
    void *next;
    var_entries *var_hash = var_hashx->first;

    /*
     * Arrays go first, without the garbage collector: there's an object or a
     * reference in every cycle, and it notices if those are released last.
     */
    for (; var_hash; var_hash = var_hash->next) {
        for (i = var_hash->used_slots; i > 0; i--) {
            if (Z_TYPE(var_hash->data[i - 1]) == IS_ARRAY) {
                zval_ptr_dtor_nogc(&var_hash->data[i - 1]);
                ZVAL_UNDEF(&var_hash->data[i - 1]);
            }
        }
    }

    var_hash = var_hashx->first;
    while (var_hash) {
        for (i = var_hash->used_slots; i > 0; i--) {
            zval_ptr_dtor(&var_hash->data[i - 1]);
        }
        next = var_hash->next;
        efree(var_hash);
        var_hash = next;
    }

    var_hash = var_hashx->first_dtor;
    while (var_hash) {
        for (i = var_hash->used_slots; i > 0; i--) {
            zval_ptr_dtor(&var_hash->data[i-1]);
        }
        next = var_hash->next;
        efree(var_hash);
        var_hash = next;
    }
}
/* }}} */

int msgpack_unserialize_uint8(msgpack_unpack_data *unpack, uint8_t data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_LONG(*obj, data);

    return 0;
}
/* }}} */

int msgpack_unserialize_uint16(msgpack_unpack_data *unpack, uint16_t data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_LONG(*obj, data);

    return 0;
}
/* }}} */

int msgpack_unserialize_uint32(msgpack_unpack_data *unpack, uint32_t data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    if (data <= (uint32_t) ZEND_LONG_MAX) {
        ZVAL_LONG(*obj, data);
    } else {
        ZVAL_DOUBLE(*obj, data);
    }

    return 0;
}
/* }}} */

/* see zend_print_ulong_to_buf() in Zend/zend_operators.h */
static inline char *print_u64_to_buf(char *buf, uint64_t num) {
	*buf = '\0';
	do {
		*--buf = (char) (num % 10) + '0';
		num /= 10;
	} while (num > 0);
	return buf;
}

int msgpack_unserialize_uint64(msgpack_unpack_data *unpack, uint64_t data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    if (data <= (uint64_t) ZEND_LONG_MAX) {
        ZVAL_LONG(*obj, data);
    } else if (data <= (uint64_t) 1 << 52) {
        ZVAL_DOUBLE(*obj, data);
    } else {
        char buf[0x20] = {0}, *ptr = print_u64_to_buf(&buf[sizeof(buf)-1], data);
        ZVAL_STRING(*obj, ptr);
    }

    return 0;
}
/* }}} */

int msgpack_unserialize_int8(msgpack_unpack_data *unpack, int8_t data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_LONG(*obj, data);

    return 0;
}
/* }}} */

int msgpack_unserialize_int16(msgpack_unpack_data *unpack, int16_t data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_LONG(*obj, data);

    return 0;
}
/* }}} */

int msgpack_unserialize_int32(msgpack_unpack_data *unpack, int32_t data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_LONG(*obj, data);

    return 0;
}
/* }}} */

int msgpack_unserialize_int64(msgpack_unpack_data *unpack, int64_t data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

#if SIZEOF_ZEND_LONG == 4
    /* like msgpack_unserialize_uint64() */
    if (data < ZEND_LONG_MIN || data > ZEND_LONG_MAX) {
        if (data >= -((int64_t) 1 << 52) && data <= (int64_t) 1 << 52) {
            ZVAL_DOUBLE(*obj, data);
        } else {
            ZVAL_STR(*obj, strpprintf(0, "%" PRId64, data));
        }
        return 0;
    }
#endif
    ZVAL_LONG(*obj, data);

    return 0;
}
/* }}} */

int msgpack_unserialize_float(msgpack_unpack_data *unpack, float data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_DOUBLE(*obj, data);

    return 0;
}
/* }}} */

int msgpack_unserialize_double(msgpack_unpack_data *unpack, double data, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_DOUBLE(*obj, data);

    return 0;
}
/* }}} */

int msgpack_unserialize_nil(msgpack_unpack_data *unpack, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_NULL(*obj);

    return 0;
}
/* }}} */

int msgpack_unserialize_true(msgpack_unpack_data *unpack, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_BOOL(*obj, 1);

    return 0;
}
/* }}} */

int msgpack_unserialize_false(msgpack_unpack_data *unpack, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_BOOL(*obj, 0);

    return 0;
}
/* }}} */

int msgpack_unserialize_str(msgpack_unpack_data *unpack, const char* base, const char* data, unsigned int len, zval **obj) /* {{{ */ {
    MSGPACK_VALIDATE_INPUT(unpack, data, len);
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    if (len == 0) {
        ZVAL_EMPTY_STRING(*obj);
    } else {
        /* TODO: check malformed input? */
        ZVAL_STRINGL(*obj, data, len);
    }

    return 0;
}
/* }}} */

int msgpack_unserialize_ext(msgpack_unpack_data *unpack, const char* base, const char* data, unsigned int len, zval **obj) /* {{{ */ {
    MSGPACK_VALIDATE_INPUT(unpack, data, len);
    MSGPACK_UNSERIALIZE_ALLOC_STACK(unpack);

    ZVAL_NULL(*obj);

    return 0;
}
/* }}} */

int msgpack_unserialize_array(msgpack_unpack_data *unpack, unsigned int count, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_VALUE(unpack);

    array_init_size(*obj, MIN(count, 1<<16));

    if (count) {
        unpack->stack[unpack->deps++] = count;
    }

    return 0;
}
/* }}} */

int msgpack_unserialize_array_item(msgpack_unpack_data *unpack, zval **container, zval *obj) /* {{{ */ {
    if (!*container || Z_TYPE_P(*container) != IS_ARRAY) {
        return -1;
    }

    SEPARATE_ARRAY(*container);
    zend_hash_next_index_insert(Z_ARRVAL_P(*container), obj);

    if (MSGPACK_IS_STACK_VALUE(obj)) {
        MSGPACK_UNSERIALIZE_FINISH_ITEM(unpack, obj, NULL);
    } else {
        Z_ADDREF_P(obj);
        MSGPACK_UNSERIALIZE_DEC_DEP(unpack);
    }

    return 0;
}
/* }}} */

int msgpack_unserialize_map(msgpack_unpack_data *unpack, unsigned int count, zval **obj) /* {{{ */ {
    MSGPACK_UNSERIALIZE_ALLOC_VALUE(unpack);

    if (count) {
        unpack->stack[unpack->deps++] = count;
    }

    unpack->type = MSGPACK_SERIALIZE_TYPE_NONE;

    if (count == 0) {
        if (MSGPACK_G(php_only) || !MSGPACK_G(assoc)) {
            object_init(*obj);
        } else {
            array_init(*obj);
        }
    } else {
        ZVAL_NULL(*obj);
    }

    return 0;
}
/* }}} */

int msgpack_unserialize_map_item(msgpack_unpack_data *unpack, zval **container, zval *key, zval *val) /* {{{ */ {
    long deps;
    zval *container_val;
    zend_string *skey = NULL;

    if (MSGPACK_G(php_only)) {
        zend_class_entry *ce;

        if (Z_TYPE_P(key) == IS_NULL) {
            unpack->type = MSGPACK_SERIALIZE_TYPE_NONE;

            if (Z_TYPE_P(val) == IS_LONG) {
                switch (Z_LVAL_P(val)) {
                    case MSGPACK_SERIALIZE_TYPE_REFERENCE:
                        ZVAL_MAKE_REF(*container);
                        break;
                    case MSGPACK_SERIALIZE_TYPE_RECURSIVE:
                    case MSGPACK_SERIALIZE_TYPE_CUSTOM_OBJECT:
                    case MSGPACK_SERIALIZE_TYPE_OBJECT_REFERENCE:
                    case MSGPACK_SERIALIZE_TYPE_OBJECT:
                    case MSGPACK_SERIALIZE_TYPE_ENUM:
                        /* for the next item, if there is one */
                        if (unpack->stack[unpack->deps - 1] > 1) {
                            unpack->type = Z_LVAL_P(val);
                        }
                        /* it replaces the whole container, which is empty unless the data is malformed */
                        zval_ptr_dtor(*container);
                        ZVAL_NULL(*container);
                        break;
                    default:
                        break;
                }
            } else if (Z_TYPE_P(val) == IS_STRING) {
                msgpack_unserialize_class(container, Z_STR_P(val), 1);
                if (unpack->stack[unpack->deps - 1] == 1) {
                    /* there are no properties to wait for */
                    msgpack_unserialize_wakeup(Z_ISREF_P(*container) ? Z_REFVAL_P(*container) : *container);
                }
#if PHP_VERSION_ID >= 70400
            } else if (Z_TYPE_P(val) == IS_ARRAY || Z_TYPE_P(val) == IS_OBJECT) {
                if (Z_TYPE_P(*container) == IS_OBJECT && IS_MAGIC_SERIALIZABLE((ce = Z_OBJCE_P(*container)))) {
                    zval param;

                    if (Z_TYPE_P(val) == IS_ARRAY) {
                        ZVAL_COPY(&param, val);
                    } else {
                        /* maps are objects without msgpack.assoc */
                        ZVAL_ARR(&param, zend_proptable_to_symtable(Z_OBJPROP_P(val), 1));
                    }

                    if (HAS_MAGIC_UNSERIALIZE(ce)) {
                        CALL_MAGIC_UNSERIALIZE(ce, Z_OBJ_P(*container), NULL, &param);
                    } else {
                        zend_string *name;
                        zval *prop;

                        ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL(param), name, prop) {
                            if (name) {
                                update_property(ce, Z_OBJPROP_P(*container), name, prop);
                            }
                        } ZEND_HASH_FOREACH_END();
                    }

                    if (EG(exception)) {
                        GC_ADD_FLAGS(Z_OBJ_P(*container), IS_OBJ_DESTRUCTOR_CALLED);
                    }
                    zval_ptr_dtor(&param);
                }
#endif
            }
            MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
            return 0;
        } else {
            int type = unpack->type;
            unpack->type = MSGPACK_SERIALIZE_TYPE_NONE;

            switch (type) {
                case MSGPACK_SERIALIZE_TYPE_CUSTOM_OBJECT:
                {
                    if (Z_TYPE_P(key) != IS_STRING || Z_TYPE_P(val) != IS_STRING) {
                        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                        return MSGPACK_UNPACK_PARSE_ERROR;
                    }

                    ce = msgpack_unserialize_class(container, Z_STR_P(key), 0);
                    if (ce == NULL) {
                        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                        return 0;
                    }
                    /* implementing Serializable */
                    if (ce->unserialize == NULL) {
                        MSGPACK_WARNING(
                            "[msgpack] (%s) Class %s has no unserializer",
                            __FUNCTION__, ZSTR_VAL(ce->name));

                        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                        return 0;
                    }

                    ce->unserialize(*container, ce, (const unsigned char *)Z_STRVAL_P(val), Z_STRLEN_P(val), NULL);

                    MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                    return 0;
                }

                case MSGPACK_SERIALIZE_TYPE_ENUM:
                {
                    if (Z_TYPE_P(key) != IS_STRING || Z_TYPE_P(val) != IS_STRING) {
                        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                        return MSGPACK_UNPACK_PARSE_ERROR;
                    }

#if PHP_VERSION_ID < 80100
                    MSGPACK_WARNING(
                        "[msgpack] (%s) Class %s is an Enum and not supported below PHP 8.1",
                        __FUNCTION__, Z_STRVAL_P(key));
#else
                    ce = msgpack_unserialize_class(container, Z_STR_P(key), 0);
                    /* Enums are not allowed to implement Serializable nor __unserialize */
                    if (ce == NULL || ce == PHP_IC_ENTRY) {
                        MSGPACK_WARNING(
                            "[msgpack] (%s) Enum definition %s could not be loaded",
                            __FUNCTION__, Z_STRVAL_P(key));

                        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                        return 0;
                    }

                    /* found class is not an Enum but a normal Class */
                    if (!(ce->ce_flags & ZEND_ACC_ENUM)) {
                        MSGPACK_WARNING(
                            "[msgpack] (%s) Class %s is expected to be an Enum",
                            __FUNCTION__, ZSTR_VAL(ce->name));

                        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                        return 0;
                    }

                    /* found Enum does not contain specified case */
                    zend_class_constant *constant = zend_hash_find_ptr(
                        CE_CONSTANTS_TABLE(ce),
                        Z_STR_P(val));
                    if (constant == NULL || !(ZEND_CLASS_CONST_FLAGS(constant) & ZEND_CLASS_CONST_IS_CASE)) {
                        MSGPACK_WARNING(
                            "[msgpack] (%s) Enum case %s does not exist in Enum %s",
                            __FUNCTION__, Z_STRVAL_P(val), ZSTR_VAL(ce->name));

                        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                        return 0;
                    }

                    zend_object *enum_instance = zend_enum_get_case(ce, Z_STR_P(val));
                    ZVAL_OBJ_COPY(*container, enum_instance);
#endif
                    MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                    return 0;
                }

                case MSGPACK_SERIALIZE_TYPE_RECURSIVE:
                case MSGPACK_SERIALIZE_TYPE_OBJECT:
                case MSGPACK_SERIALIZE_TYPE_OBJECT_REFERENCE:
                {
                    zval *rval;

                    if (Z_TYPE_P(val) != IS_LONG || Z_LVAL_P(val) < 1) {
                        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                        return MSGPACK_UNPACK_PARSE_ERROR;
                    }

                    if (!(rval = msgpack_var_access(&unpack->var_hash, Z_LVAL_P(val) - 1)))  {
                        if (UNEXPECTED(Z_LVAL_P(val) == 1 /* access the retval */)) {
                            rval = unpack->retval;
                        } else {
                            MSGPACK_WARNING("[msgpack] (%s) Invalid references value: %ld",
                                    __FUNCTION__, (long) Z_LVAL_P(val) - 1);

                            MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                            return 0;
                        }
                    }

                    if (container != NULL) {
                        zval_ptr_dtor(*container);
                    }

                    /* a map without items yet, it becomes an object without msgpack.assoc */
                    if (!MSGPACK_G(assoc) && Z_TYPE_P(rval) == IS_NULL && rval != *container) {
                        object_init(rval);
                    }

                    ZVAL_COPY(*container, rval);
                    if (type == MSGPACK_SERIALIZE_TYPE_OBJECT_REFERENCE) {
                        ZVAL_MAKE_REF(*container);
                    }

                    MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
                    return 0;
                }
            }
        }
    }

    if (Z_TYPE_P(key) != IS_LONG && Z_TYPE_P(key) != IS_STRING) {
        /* before looking at the container, a callback might replace it */
        MSGPACK_WARNING("[msgpack] (%s) illegal key type", __FUNCTION__);

        if (!MSGPACK_G(illegal_key_insert)) {
            skey = msgpack_unserialize_key(key);
        }
    }

    container_val = Z_ISREF_P(*container) ? Z_REFVAL_P(*container) : *container;

#if PHP_VERSION_ID >= 80100
    if (Z_TYPE_P(container_val) == IS_OBJECT && (Z_OBJCE_P(container_val)->ce_flags & ZEND_ACC_ENUM)) {
        /* cases are shared and have no other properties */
        if (skey) {
            zend_string_release(skey);
        }
        MSGPACK_UNSERIALIZE_FINISH_MAP_ITEM(unpack, key, val);
        return MSGPACK_UNPACK_PARSE_ERROR;
    }
#endif

    if (!MSGPACK_IS_STACK_VALUE(val)) {
        Z_ADDREF_P(val);
    }

    if (Z_TYPE_P(container_val) != IS_ARRAY && Z_TYPE_P(container_val) != IS_OBJECT) {
        /* null, unless a callback has replaced it */
        zval_ptr_dtor(container_val);
        ZVAL_NULL(container_val);

        if (!MSGPACK_G(assoc)) {
            object_init(container_val);
        }
    }

    if (Z_TYPE_P(container_val) == IS_OBJECT) {
        switch (Z_TYPE_P(key)) {
            case IS_LONG:
                if (!update_property_index(Z_OBJPROP_P(container_val), Z_LVAL_P(key), val)) {
                    zval_ptr_dtor(val);
                    MSGPACK_WARNING(
                            "[msgpack] (%s) illegal offset type, skip this decoding",
                            __FUNCTION__);
                }
                break;
            case IS_STRING:
                if (Z_OBJCE_P(container_val) != PHP_IC_ENTRY) {
                    update_property(Z_OBJCE_P(container_val), Z_OBJPROP_P(container_val), Z_STR_P(key), val);
                    zval_ptr_dtor(key);
                    zval_ptr_dtor(val);
                } else {
                    if (!zend_hash_update(Z_OBJPROP_P(container_val), Z_STR_P(key), val)) {
                        zval_ptr_dtor(val);
                        MSGPACK_WARNING(
                                "[msgpack] (%s) illegal offset type, skip this decoding",
                                __FUNCTION__);
                    }
                    zval_ptr_dtor(key);
                }
                break;
            default:
                if (skey) {
                    zend_hash_update(Z_OBJPROP_P(container_val), skey, val);
                    zend_string_release(skey);
                } else if (MSGPACK_G(illegal_key_insert)) {
                    Z_TRY_ADDREF_P(key);
                    if (!update_property_index(Z_OBJPROP_P(container_val), zend_hash_num_elements(Z_OBJPROP_P(container_val)), key)) {
                        zval_ptr_dtor(key);
                    }
                    if (!update_property_index(Z_OBJPROP_P(container_val), zend_hash_num_elements(Z_OBJPROP_P(container_val)), val)) {
                        zval_ptr_dtor(val);
                    }
                } else {
                    zval_ptr_dtor(val);
                }
                break;
        }
    } else {
        if (Z_TYPE_P(container_val) != IS_ARRAY) {
            array_init_size(container_val, MIN(unpack->stack[unpack->deps - 1], 1<<16));
#if PHP_VERSION_ID >= 70300
            /* avoid re-alloc due packed..mixed conversion */
            zend_hash_real_init_mixed(Z_ARRVAL_P(container_val));
#endif
        }
        SEPARATE_ARRAY(container_val);
        switch (Z_TYPE_P(key)) {
            case IS_LONG:
                if (!zend_hash_index_update(Z_ARRVAL_P(container_val), Z_LVAL_P(key), val)) {
                    zval_ptr_dtor(val);
                    MSGPACK_WARNING(
                            "[msgpack] (%s) illegal offset type, skip this decoding",
                            __FUNCTION__);
                }
                break;
            case IS_STRING:
                if (!zend_symtable_update(Z_ARRVAL_P(container_val), Z_STR_P(key), val)) {
                    zval_ptr_dtor(val);
                    MSGPACK_WARNING(
                            "[msgpack] (%s) illegal offset type, skip this decoding",
                            __FUNCTION__);
                }
                zval_ptr_dtor(key);
                break;
            default:
                if (skey) {
                    zend_symtable_update(Z_ARRVAL_P(container_val), skey, val);
                    zend_string_release(skey);
                } else if (MSGPACK_G(illegal_key_insert)) {
                    Z_TRY_ADDREF_P(key);
                    if (!zend_hash_next_index_insert(Z_ARRVAL_P(container_val), key)) {
                        zval_ptr_dtor(key);
                    }
                    if (!zend_hash_next_index_insert(Z_ARRVAL_P(container_val), val)) {
                        zval_ptr_dtor(val);
                    }
                } else {
                    zval_ptr_dtor(val);
                }
                break;
        }
    }

    if (MSGPACK_IS_STACK_VALUE(val)) {
        msgpack_stack_pop(&unpack->var_hash, val);
    }
    if (MSGPACK_IS_STACK_VALUE(key)) {
        /* just in case for malformed data */
        msgpack_stack_pop(&unpack->var_hash, key);
    }

    deps = unpack->deps - 1;
    unpack->stack[deps]--;
    if (unpack->stack[deps] == 0) {
        /* wakeup */
        unpack->deps--;
        if (MSGPACK_G(php_only)) {
            msgpack_unserialize_wakeup(container_val);
        }
    }

    return 0;
}
/* }}} */

/*
 * Local variables:
 * tab-width: 4
 * c-basic-offset: 4
 * End:
 * vim600: noet sw=4 ts=4 fdm=marker
 * vim<600: noet sw=4 ts=4
 */
