--TEST--
Back references to values in containers that grow while unpacking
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

$user = new User;

// a nested array that is smaller than its parent
$array = array("owner" => $user);
for ($i = 1; $i <= 8; $i++) {
    $array["k$i"] = $i;
}
$array["child"] = array("x" => "something else");
$array["editor"] = $user;

$unpacked = msgpack_unpack(msgpack_pack($array));
var_dump($unpacked["editor"] instanceof User);
var_dump($unpacked["editor"] === $unpacked["owner"]);

// more properties than the initial size of a property table
$object = new stdClass;
$object->owner = $user;
for ($i = 1; $i <= 8; $i++) {
    $object->{"p$i"} = $i;
}
$object->child = new stdClass;
$object->child->x = "something else";
$object->editor = $user;

$unpacked = msgpack_unpack(msgpack_pack($object));
var_dump($unpacked->editor instanceof User);
var_dump($unpacked->editor === $unpacked->owner);

// more elements than the limit for the initial size of an array
$array = array($user);
for ($i = 1; $i < 70000; $i++) {
    $array[] = new User;
}
$array[] = $user;

$unpacked = msgpack_unpack(msgpack_pack($array));
var_dump(count($unpacked));
var_dump($unpacked[70000] === $unpacked[0]);
?>
OK
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(true)
int(70001)
bool(true)
OK
