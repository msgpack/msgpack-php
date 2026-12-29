--TEST--
Unpack as many nested maps as supported
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
$data = "value";
for ($i = 0; $i < 1024; $i++) {
    $data = array("key$i" => $data);
    if ($i >= 1021) {
        var_dump(msgpack_unpack(msgpack_pack($data)) === $data);
    }
}
?>
OK
--EXPECT--
bool(true)
bool(true)
bool(true)
OK
