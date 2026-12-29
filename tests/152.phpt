--TEST--
Classes that are not serializable cannot be unpacked
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
foreach (array("MessagePack", "MessagePackUnpacker", "Closure") as $class) {
    try {
        msgpack_unpack("\x81\xc0" . msgpack_pack($class));
    } catch (Exception $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
Unserialization of 'MessagePack' is not allowed
Unserialization of 'MessagePackUnpacker' is not allowed
Unserialization of 'Closure' is not allowed
