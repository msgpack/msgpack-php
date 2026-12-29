--TEST--
Unpack objects without msgpack.assoc
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--INI--
msgpack.assoc=0
--FILE--
<?php
foreach (msgpack_unpack(msgpack_pack(array(1 => "one", 2 => "two"))) as $key => $value) {
    echo "$key: $value\n";
}

echo msgpack_unpack(msgpack_pack(new DateTime("2026-12-29 UTC")))->format("Y-m-d"), "\n";

$parent = new stdClass;
$parent->child = new stdClass;
$parent->child->parent = $parent;
$unpacked = msgpack_unpack(msgpack_pack($parent));
var_dump($unpacked->child->parent === $unpacked);
?>
OK
--EXPECT--
1: one
2: two
2026-12-29
bool(true)
OK
