--TEST--
null is the same as leaving out an optional argument
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
var_dump(msgpack_unpack("\x91\x01", null) === array(1));

$packer = new MessagePack;
var_dump($packer->unpack("\x91\x02", null) === array(2));

$unpacker = new MessagePackUnpacker;
$unpacker->feed("\x91\x03");
var_dump($unpacker->execute(null));
var_dump($unpacker->data(null) === array(3));
?>
OK
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(true)
OK
