--TEST--
Unserialize invalid random data
--SKIPIF--
<?php
if (!extension_loaded('msgpack')) {
    die("skip");
}
if (PHP_VERSION_ID < 70400) {
    die("skip objects as keys are fatal before PHP 7.4");
}
?>
--FILE--
<?php
$datas = array(
    87817,
    -1,
    array(1,2,3,"testing" => 10, "foo"),
    true,
    false,
    0.187182,
    "dakjdh98389\000",
    null,
    (object)array(1,2,3),
);

error_reporting(0);

foreach ($datas as $data)
{
    $str = msgpack_serialize($data);
    $len = strlen($str);

    for ($j = 0; $j < 200; $j++)
    {
        for ($i = 0; $i < $len - 1; $i++)
        {
            $sub = substr($str, 0, $i);
            $sub .= random_bytes(30);
            $php_errormsg = null;
            $v = msgpack_unserialize($sub);
        }
    }
}
?>
OK
--EXPECT--
OK
