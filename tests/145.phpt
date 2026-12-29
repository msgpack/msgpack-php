--TEST--
Back references after repeated and temporary references
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
class A {
    public $a = 1;
}

class B {
    public $b = 2;
}

class Temporary {
    public $list;

    public function __construct($value) {
        $this->list = array($value);
    }

    public function __serialize() {
        $list = $this->list;
        return array(&$list, &$list);
    }

    public function __unserialize($data) {
        $this->list = $data[1];
    }
}

class Rows {
    public function __serialize() {
        return array_fill(0, 512, array("row"));
    }

    public function __unserialize($data) {
    }
}

class References {
    public $list = array();

    public function __serialize() {
        $list = array();
        for ($i = 0; $i < 500; $i++) {
            $value = array("value");
            $list[] = &$value;
            unset($value);
        }
        return $list;
    }

    public function __unserialize($data) {
        $this->list = $data;
    }
}

$a = new A;
$b = new B;
$list = array(1);

$unpacked = msgpack_unpack(msgpack_pack(array(&$a, &$a, $b, $b)));
echo get_class($unpacked[1]), get_class($unpacked[2]), get_class($unpacked[3]), "\n";

$unpacked = msgpack_unpack(msgpack_pack(array(&$list, &$list, $b, $b)));
echo gettype($unpacked[1]), get_class($unpacked[2]), get_class($unpacked[3]), "\n";

$unpacked = msgpack_unpack(msgpack_pack(array(new Temporary("x"), new Temporary("y"), new Temporary("z"))));
foreach ($unpacked as $temporary) {
    echo $temporary->list[0];
}
echo "\n";

$unpacked = msgpack_unpack(msgpack_pack(array(new Rows, new References)));
foreach ($unpacked[1]->list as $i => $value) {
    if ($value !== array("value")) {
        echo "wrong value at $i\n";
    }
}
?>
OK
--EXPECT--
ABB
arrayBB
xyz
OK
