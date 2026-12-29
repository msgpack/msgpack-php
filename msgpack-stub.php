<?php

class MessagePack {

    public const OPT_PHPONLY = -1001;
    public const OPT_ASSOC = -1002;
    public const OPT_FORCE_F32 = -1003;

    public function __construct(bool $opt = true) {}

    public function pack(mixed $value): string {}

    public function setOption(int $option, mixed $value): bool {}

    public function unpack(string $str, array|string|object|null $object = null): mixed {}

    public function unpacker(): MessagePackUnpacker {}
}

class MessagePackUnpacker {

    public function __construct(bool $opt = true) {}

    public function __destruct() {}

    public function data(string|object|null $object = null): mixed {}

    public function execute(?string $str = null, int|float|null &$offset = null): bool {}

    public function feed(string $str): bool {}

    public function reset(): void {}

    public function setOption(int $option, mixed $value): bool {}
}

function msgpack_serialize(mixed $value): string {}

/**
 * alias for msgpack_serialize()
 */
function msgpack_pack(mixed $value): string {}

function msgpack_unserialize(string $str, array|string|object|null $object = null): mixed {}

/**
 * alias for msgpack_unserialize()
 */
function msgpack_unpack(string $str, array|string|object|null $object = null): mixed {}
