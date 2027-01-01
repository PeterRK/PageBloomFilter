// Copyright (c) 2023, Ruan Kunliang.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

using NUnit.Framework;
using static PageBloomFilter.Hash;

namespace PageBloomFilter.Tests {
    public class HashTest {
        [Test]
        public void StableTest() {
            var path = Path.Combine(TestContext.CurrentContext.TestDirectory, "hash128.txt");
            foreach (var line in File.ReadLines(path)) {
                var fields = line.Split(' ');
                var key = fields[0] == "-" ? Array.Empty<byte>() : Convert.FromHexString(fields[0]);
                var expected = new V128(Convert.ToUInt64(fields[1], 16), Convert.ToUInt64(fields[2], 16));
                Assert.That(Hash128(key), Is.EqualTo(expected), fields[0]);
            }
        }
    }
}
