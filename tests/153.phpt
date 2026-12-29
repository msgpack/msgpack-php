--TEST--
Classes with __serialize() only, and data for Serializable
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
if (PHP_VERSION_ID < 70400) {
    die("skip PHP >= 7.4 only");
}
?>
--INI--
error_reporting=E_ALL & ~E_DEPRECATED
--FILE--
<?php
class Point {
    public $x = 1;
    protected $y = 2;

    public function __serialize(): array {
        return array("x" => 3, "\0*\0y" => 4);
    }

    public function sum() {
        return $this->x + $this->y;
    }
}

class Text implements Serializable {
    public $text;

    public function serialize() {
        return "text";
    }

    public function unserialize($data) {
        $this->text = $data;
    }
}

var_dump(msgpack_unpack(msgpack_pack(new Point))->sum());
var_dump(msgpack_unpack(msgpack_pack(new Text))->text);
?>
OK
--EXPECT--
int(7)
string(4) "text"
OK
