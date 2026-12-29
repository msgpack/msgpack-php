--TEST--
Pack something else while packing
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
class User {
    public $name = "alice";
}

class Envelope {
    public $content;
    public $payload;

    public function __construct($content) {
        $this->content = $content;
    }

    public function __sleep() {
        $this->payload = msgpack_pack($this->content);
        return array("payload");
    }

    public function __wakeup() {
        $this->content = msgpack_unpack($this->payload);
    }
}

class Temporary {
    public function __destruct() {
        msgpack_pack(array("destructor"));
    }
}

class Holder {
    public function __serialize() {
        return array(new Temporary);
    }

    public function __unserialize($data) {
    }
}

$sender = new User;
$receiver = new User;
$unpacked = msgpack_unpack(msgpack_pack(array($sender, new Envelope(array($sender, $sender)), $receiver, $receiver)));

$content = $unpacked[1]->content;
var_dump($content[0] instanceof User, $content[0] === $content[1]);
var_dump($unpacked[2] instanceof User, $unpacked[2] === $unpacked[3]);

var_dump(msgpack_unpack(msgpack_pack(new Holder)) instanceof Holder);
?>
OK
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
OK
