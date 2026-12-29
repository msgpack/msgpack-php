--TEST--
Standalone scalar packing preserves wire types across calls to both APIs
--SKIPIF--
<?php if (!extension_loaded("msgpack")) print "skip"; ?>
--INI--
msgpack.force_f32=0
--FILE--
<?php
$packer = new MessagePack();
foreach ([null, false, true, -1, 128, 1.5, "a\0b"] as $value) {
    $packed = msgpack_pack($value);
    echo bin2hex($packed), " ";
    var_dump($packer->pack($value) === $packed && msgpack_unpack($packed) === $value);
}
$object = new stdClass();
$pair = msgpack_unpack(msgpack_pack([$object, $object]));
var_dump($pair[0] === $pair[1]);
?>
--EXPECT--
c0 bool(true)
c2 bool(true)
c3 bool(true)
ff bool(true)
cc80 bool(true)
cb3ff8000000000000 bool(true)
a3610062 bool(true)
bool(true)
