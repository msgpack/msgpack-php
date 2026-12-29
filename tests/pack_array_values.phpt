--TEST--
List and map values use the same integer and string encoding as standalone values
--SKIPIF--
<?php if (!extension_loaded("msgpack")) print "skip"; ?>
--FILE--
<?php
$number = 42;
$values = [PHP_INT_MIN, -33, 127, 128, PHP_INT_MAX, "a\0b", str_repeat('x', 32), &$number];
foreach ([0, 1] as $str8) {
    ini_set('msgpack.use_str8_serialization', $str8);
    $list = "\x98";
    $map = "\x88";
    $entries = [];
    foreach ($values as $i => $value) {
        $key = "k$i";
        $entries[$key] = $value;
        $list .= msgpack_pack($value);
        $map .= msgpack_pack($key) . msgpack_pack($value);
    }
    var_dump(msgpack_pack($values) === $list);
    var_dump(msgpack_pack($entries) === $map);
}
?>
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(true)
