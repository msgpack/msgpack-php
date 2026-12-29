--TEST--
Objects that have nothing to pack
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--INI--
error_reporting=E_ALL & ~E_DEPRECATED & ~E_NOTICE
--FILE--
<?php
class Connection {
    public $handle = 1;

    public function __sleep() {
        return array();
    }

    public function __wakeup() {
        $this->handle = 2;
    }
}

class Guard {
    public function __wakeup() {
        throw new Exception("not allowed");
    }
}

class SerializeNull implements Serializable {
    public function serialize() {
        return null;
    }

    public function unserialize($data) {
    }
}

class SleepNull {
    public function __sleep() {
    }
}

$unpacked = msgpack_unpack(msgpack_pack(array(new Connection, 3)));
var_dump($unpacked[0]->handle, $unpacked[1]);

try {
    msgpack_unpack(msgpack_pack(new Guard));
} catch (Exception $e) {
    echo $e->getMessage(), "\n";
}

// packed as nil, which doesn't take a number
$object = new stdClass;
foreach (array(new SerializeNull, new SleepNull) as $null) {
    $unpacked = msgpack_unpack(msgpack_pack(array($null, $null, $object, $object)));
    var_dump($unpacked[0], $unpacked[1], $unpacked[2] == $object, $unpacked[3] === $unpacked[2]);
}
?>
OK
--EXPECT--
int(2)
int(3)
not allowed
NULL
NULL
bool(true)
bool(true)
NULL
NULL
bool(true)
bool(true)
OK
