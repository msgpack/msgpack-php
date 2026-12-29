--TEST--
Issue #177 (use after free with incomplete data)
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
var_dump(@msgpack_unpack(hex2bin("de06000000c09baa316e3b303e66656367675203060657545563343864643600000000")));
var_dump(@msgpack_unpack(hex2bin("85c0954500000000")));
?>
OK
--EXPECT--
bool(false)
bool(false)
OK
