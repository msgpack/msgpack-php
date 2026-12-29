--TEST--
Enum cases cannot be changed by malformed data
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
if (PHP_VERSION_ID < 80100) {
    die("skip PHP >= 8.1 only");
}
?>
--FILE--
<?php
enum Status {
    case Active;
}

var_dump(@msgpack_unpack("\x83\xc0\x06\xa6Status\xa6Active\xa4name\x05"));
var_dump(Status::Active->name);
?>
OK
--EXPECT--
bool(false)
string(6) "Active"
OK
