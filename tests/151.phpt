--TEST--
Malformed type information
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
class Node {
    public $child;
    public $parent;

    public function __destruct() {
        if ($this->child) {
            $this->child->parent = null;
        }
    }
}

class Cache {
    public $text;
    public $ready;

    public function __wakeup() {
        $this->text = str_repeat("x", 3);
        $this->ready = true;
    }

    public function __toString() {
        $this->text = str_repeat("x", 3);
        return "key";
    }
}

$malformed = array(
    "custom object without a string" => "\x82\xc0\x03\xa8stdClass\x05",
    "enum without a string" => "\x82\xc0\x06\xa8stdClass\x05",
    "back reference without a number" => "\x82\xc0\x05\x00\xa1x",
    "back reference to a negative number" => "\x82\xc0\x05\x00\xd3\x80\0\0\0\0\0\0\0",
);
foreach ($malformed as $what => $packed) {
    echo $what, ": ";
    var_dump(@msgpack_unpack($packed));
}

// a second type replaces the first one
var_dump(@msgpack_unpack("\x82\xc0\xa8stdClass\xc0\xa8stdClass") == new stdClass);
var_dump(@msgpack_unpack("\x83\xc0\xa8stdClass\xc0\x05\x00\x7f"));

// the destructor of the replaced object resets the new one
var_dump(@msgpack_unpack("\x84\xc0\x01\xc0\xa4Node\xa5child\x82\xc0\xa4Node\xa6parent\x82\xc0\x05\x00\x01\xc0\xa8stdClass"));

// the type of a nested map doesn't apply to its parent
var_dump(count(@msgpack_unpack("\x82\x00\x01\x91\x81\xc0\x02\x01")));

// more elements than fit a signed 32-bit integer
var_dump(@msgpack_unpack("\x91\xdd\x80\x00\x00\x01\x01\x01\x01"));

// arrays that contain themselves
var_dump(count(@msgpack_unpack("\x91\x93\x01\x82\xc0\x02\x00\x02\x05")));
var_dump(count(@msgpack_unpack("\x91\x83\x01\x01\x02\x82\xc0\x02\x00\x02\x03\x03")));
var_dump(@msgpack_unpack("\x92\x83\xc0\x01\xa1a\x82\xc0\x02\x00\x02\xa1b"));

// a class that cannot be instantiated
try {
    msgpack_unpack("\x82\xa1a\x01\xc0\xa9Countable");
} catch (Error $error) {
    echo get_class($error), "\n";
}

// callbacks that replace what is being unpacked
var_dump(count(msgpack_unpack("\x91\x83\xc0\x01\xa1a\x82\xc0\xa5Cache\xa4text\x82\xc0\x05\x00\x02\xa1b\x05")[0]));
var_dump(count(@msgpack_unpack("\x91\x82\xc0\x01\x82\xc0\xa5Cache\xa4text\x82\xc0\x05\x00\x02\x05")[0]));
var_dump(msgpack_unpack("\x91\x83\xc0\x01\xc0\xa5Cache\xa4text\x82\xc0\x05\x00\x02")[0]);

// containers as keys
ini_set("msgpack.illegal_key_insert", 1);
var_dump(count(@msgpack_unpack("\x81\x91\xa3abc\x02")));

// an error at the very first byte
var_dump(@msgpack_unpack("\xc1"), gettype(@msgpack_unpack("\xc1", "stdClass")));
?>
OK
--EXPECT--
custom object without a string: bool(false)
enum without a string: bool(false)
back reference without a number: bool(false)
back reference to a negative number: bool(false)
bool(true)
NULL
NULL
int(2)
bool(false)
int(1)
int(1)
bool(false)
Error
int(2)
int(1)
string(3) "xxx"
int(2)
bool(false)
string(6) "object"
OK
