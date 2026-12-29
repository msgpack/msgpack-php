--TEST--
Unpack to classes with different kinds of properties
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
class Page {
    public $sizes = array(0);
    public $title;
}

class Pair {
    public $a;
    public $b;
}

abstract class Shape {
    public $a;
}

class Order {
    public $items = array();
}

$page = msgpack_unpack(msgpack_pack(array(array(10, 20), "title")), "Page");
var_dump($page->sizes === array(10, 20), $page->title);

// neither a list nor a map with the names of the properties
var_dump(@msgpack_unpack("\x82\x01\xa1x\xa1a\xa1y", "Pair"));

// a message that doesn't fit is dropped, once
$unpacker = new MessagePackUnpacker;
$kept = array();
for ($i = 0; $i < 5; $i++) {
    $unpacker->feed("\x91\x92\xa5order\x01");
    $unpacker->execute();
    var_dump(@$unpacker->data("Order"));
    $kept[] = array("kept", $i);
}
var_dump($kept[0] === array("kept", 0));

try {
    msgpack_unpack("\x91\x01", "Shape");
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
?>
OK
--EXPECT--
bool(true)
string(5) "title"
NULL
NULL
NULL
NULL
NULL
NULL
bool(true)
Cannot instantiate abstract class Shape
OK
