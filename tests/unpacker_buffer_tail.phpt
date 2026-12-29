--TEST--
MessagePackUnpacker preserves unread messages and partial frames across data and reset
--SKIPIF--
<?php if (!extension_loaded("msgpack")) print "skip"; ?>
--FILE--
<?php
$u = new MessagePackUnpacker();
$last = msgpack_pack(str_repeat("a\0", 4096));
$u->feed(msgpack_pack(1) . msgpack_pack(2) . substr($last, 0, 50));
var_dump($u->execute(), $u->data());
$u->reset();
var_dump($u->execute(), $u->data());
$u->feed(substr($last, 50));
var_dump($u->execute(), $u->data() === str_repeat("a\0", 4096));
$u->feed(msgpack_pack(3));
var_dump($u->execute(), $u->data());
?>
--EXPECT--
bool(true)
int(1)
bool(true)
int(2)
bool(true)
bool(true)
bool(true)
int(3)
