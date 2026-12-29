--TEST--
Cycles that are dropped while unpacking can be collected
--SKIPIF--
<?php
if (!extension_loaded("msgpack")) {
    die("skip");
}
?>
--FILE--
<?php
class Node {
    public $other;
}

class Page {
    public $cache;

    public function __wakeup() {
        $this->cache = null;
        gc_collect_cycles();
    }
}

$page = new Page;
$page->cache = new Node;
$page->cache->other = new Node;
$page->cache->other->other = $page->cache;
$packed = msgpack_pack($page);
unset($page);
gc_collect_cycles();

msgpack_unpack($packed);
var_dump(gc_collect_cycles());
?>
OK
--EXPECT--
int(2)
OK
