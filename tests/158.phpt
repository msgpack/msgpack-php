--TEST--
Clone MessagePack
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

$packer = new MessagePack(false);
$clones = array();
for ($i = 0; $i < 10; $i++) {
    $clones[] = clone $packer;
}
var_dump(bin2hex($clones[9]->pack(new A)));

foreach ($clones as $clone) {
    $clone->setOption(MessagePack::OPT_PHPONLY, true);
}
var_dump(bin2hex($clones[9]->pack(new A)));
var_dump(bin2hex($packer->pack(new A)));
?>
OK
--EXPECT--
string(4) "9101"
string(14) "82c0a141a16101"
string(4) "9101"
OK
