--TEST--
MessagePackUnpacker with incomplete, unfetched and malformed messages
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
class Point {
    public $x;
}

$unpacker = new MessagePackUnpacker;

// incomplete
$unpacker->feed("\x93\x01\x02");
var_dump($unpacker->execute());
$unpacker->reset();

// the first one isn't fetched
$unpacker->feed("\x91\x03\x91\x04");
var_dump($unpacker->execute(), $unpacker->execute());
var_dump($unpacker->data() === array(4));

// nothing more to read, the last one can still be fetched
$unpacker->feed("\x91\x05\x91\x06");
while ($unpacker->execute());
var_dump($unpacker->data() === array(6));

// packed from a reference
$unpacker->feed("\x82\xc0\x01\xa1x\x01\x82\xc0\x01\xa1x\x01");
var_dump($unpacker->execute());
var_dump($unpacker->data() === array("x" => 1));
var_dump($unpacker->execute(), @$unpacker->data("Point")->x);

// malformed, it goes on behind the error
$unpacker->feed("\xc1\x82\xc0\x05\x00\xc0\x91\x07");
var_dump($unpacker->execute(), $unpacker->execute(), $unpacker->execute());
var_dump($unpacker->data() === array(7));

// offsets
$offset = 1.0;
var_dump($unpacker->execute("\x01\x91\x08", $offset), $offset);
var_dump($unpacker->data() === array(8));
$offset = 100;
var_dump($unpacker->execute("\x01", $offset));

// a destructor that uses the unpacker
class Job {
    public $id;

    public function __destruct() {
        global $unpacker;
        if ($unpacker) {
            $unpacker->reset();
        }
    }
}
$unpacker->feed("\x82\xc0\xa3Job\xa2id\x01\x91\x09\x91\x0a");
var_dump($unpacker->execute(), $unpacker->execute());
$unpacker->reset();

// nothing is freed twice or not at all, whether the destructor runs or not
class SubUnpacker extends MessagePackUnpacker {
    public function __construct() {
    }

    public function __destruct() {
    }
}
$unpacker->feed("\x92\xa3abc");
$unpacker->execute();
$unpacker->__destruct();
unset($unpacker);

$unpacker = new SubUnpacker;
$unpacker->feed("\x92\xa3abc");
var_dump($unpacker->execute());
unset($unpacker);
?>
OK
--EXPECT--
bool(false)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
int(1)
bool(false)
bool(false)
bool(true)
bool(true)
bool(true)
int(3)
bool(true)
bool(false)
bool(true)
bool(true)
bool(false)
OK
