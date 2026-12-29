--TEST--
Issue #176 (memory leak with an array as map key)
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
$unpacked = @msgpack_unpack(hex2bin("89716235369266a1b030656238313037383332393464363764"));
var_dump(count($unpacked), $unpacked["Array"]);
?>
OK
--EXPECT--
int(8)
int(48)
OK
