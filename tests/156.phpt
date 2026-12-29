--TEST--
Session data that is incomplete or isn't an array
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
if (!extension_loaded("session")) {
    die("skip - need ext/session");
}
?>
--INI--
session.serialize_handler=msgpack
session.use_cookies=0
session.cache_limiter=
--FILE--
<?php
class User {
    public $name;
}

session_start();

session_decode("\x93\x01\x02");
var_dump($_SESSION);

session_decode("\x82\xc0\xa4User\xa4name\xa5alice");
var_dump($_SESSION);
session_abort();
?>
OK
--EXPECT--
array(0) {
}
array(1) {
  ["name"]=>
  string(5) "alice"
}
OK
