--TEST--
Issue #67 (int64_t that doesn't fit into an integer on 32-bit)
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
if (PHP_INT_SIZE !== 4)
    die("skip this test is for 32-bit platforms only");
?>
--INI--
precision=17
--FILE--
<?php
var_dump(msgpack_unpack("\xd3"."\xff\xff\xff\xff"."\x80\x00\x00\x00")); // -2^31
var_dump(msgpack_unpack("\xd3"."\xff\xff\xff\xff"."\x7f\xff\xff\xff")); // -2^31 - 1
var_dump(msgpack_unpack("\xd3"."\x00\x00\x00\x01"."\x00\x00\x00\x00")); // 2^32
var_dump(msgpack_unpack("\xd3"."\xff\xf0\x00\x00"."\x00\x00\x00\x00")); // -2^52
var_dump(msgpack_unpack("\xd3"."\x80\x00\x00\x00"."\x00\x00\x00\x00")); // -2^63
?>
OK
--EXPECT--
int(-2147483648)
float(-2147483649)
float(4294967296)
float(-4503599627370496)
string(20) "-9223372036854775808"
OK
