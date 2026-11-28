import math
import struct
import sys
import time
import weakref

from _pbf import PageBloomFilter as _NativePageBloomFilter

__all__ = ["PageBloomFilter"]

_LN2 = math.log(2.0)
_MAX_PAGE_NUM = 1 << 18


class PageBloomFilter:
    def __init__(self, way, page_level, page_num, unique_cnt=0, data=None):
        self._native = _NativePageBloomFilter(way, page_level, page_num, unique_cnt, data)

    @property
    def way(self):
        return self._native.way

    @property
    def page_level(self):
        return self._native.page_level

    @property
    def page_num(self):
        return self._native.page_num

    @property
    def unique_cnt(self):
        return self._native.unique_cnt

    @property
    def data(self):
        return self._native.data

    def clear(self):
        self._native.clear()

    def set(self, key):
        return self._native.set(key)

    def test(self, key):
        return self._native.test(key)

    def capacity(self):
        return self._native.capacity()

    def virtual_capacity(self, fpr):
        return self._native.virtual_capacity(fpr)

    def export_state(self):
        return self._native.export_state()

    def __contains__(self, key):
        return key in self._native

    def __repr__(self):
        return repr(self._native)

    @staticmethod
    def best_way(fpr):
        if fpr > 0.1:
            fpr = 0.1
        elif fpr < 0.0005:
            fpr = 0.0005

        way = round(-math.log2(fpr))
        if way < 4:
            return 4
        if way > 8:
            return 8
        return way

    @classmethod
    def create(cls, item, fpr):
        if item < 1:
            item = 1

        if fpr > 0.1:
            fpr = 0.1
        elif fpr < 0.0005:
            fpr = 0.0005

        w = -math.log2(fpr)
        bpi = w / (_LN2 * 8.0)
        if w > 9.0:
            x = w - 7.0
            bpi *= 1.0 + 0.0025 * x * x
        elif w > 3.0:
            bpi *= 1.01

        way = cls.best_way(fpr)
        n = int(bpi * item)
        page_level = 12
        for i in range(6, 12):
            if n >= (1 << (i + 4)):
                continue
            page_level = i
            if page_level < (8 - 8 / way):
                page_level += 1
            break

        page_num = (n + (1 << page_level) - 1) >> page_level
        if page_num == 0:
            page_num = 1
        if page_num >= _MAX_PAGE_NUM:
            raise OverflowError("too many items")

        return cls(way, page_level, page_num)

    @classmethod
    def restore(cls, way, page_level, data, unique_cnt=0):
        page_num = memoryview(data).nbytes >> page_level
        return cls(way, page_level, page_num, unique_cnt=unique_cnt, data=data)


def _test_create():
    bf = PageBloomFilter.create(500, 0.01)
    assert bf.way == 7
    assert bf.page_level == 7
    assert len(bf.data) == 640


def _test_operate(way):
    bf = PageBloomFilter(way, 7, 3)

    for i in range(200):
        assert bf.set(struct.pack("<q", i))

    for i in range(200):
        assert bf.test(struct.pack("<q", i))

    for i in range(200, 400):
        assert not bf.test(struct.pack("<q", i))


def _test_restore_typed_bitmap():
    bf = PageBloomFilter(7, 7, 1)
    assert bf.set(b"typed bitmap")
    with bf.data.cast("I") as words:
        restored = PageBloomFilter.restore(7, 7, words, bf.unique_cnt)
    assert restored.page_num == 1
    assert restored.export_state() == bf.export_state()
    assert restored.test(b"typed bitmap")


def _test_page_num_limit():
    try:
        _NativePageBloomFilter(4, 6, 1 << 18)
    except OverflowError:
        pass
    else:
        raise AssertionError("page count at the exclusive limit must be rejected")


def _test_bitmap_view_lifetime():
    class NativeFilter(_NativePageBloomFilter):
        pass

    bf = NativeFilter(4, 6, 1)
    baseline = sys.getrefcount(bf)
    for _ in range(5):
        view = bf.data
        assert view.readonly
        del view
    assert sys.getrefcount(bf) == baseline

    view = bf.data
    assert not any(view)
    assert bf.set(b"view lifetime")
    assert any(view)
    try:
        view[0] = 1
    except TypeError:
        pass
    else:
        raise AssertionError("bitmap view must be read-only")
    bf.clear()
    assert not any(view)
    assert bf.set(b"view lifetime")
    expected = bytes(view)

    reference = weakref.ref(bf)
    del bf
    assert reference() is not None
    assert bytes(view) == expected
    view.release()
    assert reference() is None


def _test_bitmap_view_reinitialization():
    bf = _NativePageBloomFilter(4, 6, 1)
    assert bf.set(b"existing key")
    view = bf.data
    derived = view[:]
    view.release()
    try:
        bf.__init__(4, 6, 2)
    except BufferError:
        pass
    else:
        raise AssertionError("reinitialization must not invalidate bitmap views")
    assert bf.page_num == 1
    assert bf.test(b"existing key")
    assert bytes(derived) == bytes(bf.data)
    derived.release()
    bf.__init__(4, 6, 2)
    assert bf.page_num == 2
    assert not any(bf.data)


def _test_invalid_page_levels():
    for page_level in (0, 5, 14, 31, 63, 64, 65, (1 << 32) - 1):
        try:
            _NativePageBloomFilter(4, page_level, 1)
        except ValueError:
            pass
        else:
            raise AssertionError("invalid page level must be rejected")


def _test_stable_bitmap_layout():
    bf = PageBloomFilter.create(1, 0.01)
    keys = (
        b"alpha",
        "中文键".encode("utf-8"),
        b"",
        bytes((0x00, 0x01, 0x02, 0x03, 0xFF)),
    )
    for key in keys:
        assert bf.set(key)

    expected = bytes.fromhex(
        "0000000010000000000000004000000000000000000000100100000000010000"
        "0000000200000000000000000000040000000000040000008040000000000000"
        "0000004000004180020000002000000000000100080080000000800000000010"
        "0000000080000000000000000000410000800040000000800000000000002000"
    )
    assert bf.data == expected


def test():
    _test_create()
    _test_restore_typed_bitmap()
    _test_page_num_limit()
    _test_bitmap_view_lifetime()
    _test_bitmap_view_reinitialization()
    _test_invalid_page_levels()
    _test_stable_bitmap_layout()
    for i in range(4, 9):
        _test_operate(i)

