// Copyright (c) 2023, Ruan Kunliang.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

package com.github.peterrk.pbf;

import com.github.peterrk.pbf.Hash.V128;
import org.junit.jupiter.api.Assertions;
import org.junit.jupiter.api.Test;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.Objects;

public class HashTest {
    @Test
    public void stableTest() throws IOException {
        try (BufferedReader vectors = new BufferedReader(new InputStreamReader(
                Objects.requireNonNull(getClass().getResourceAsStream("/hash128.txt")),
                StandardCharsets.US_ASCII))) {
            String line;
            while ((line = vectors.readLine()) != null) {
                String[] fields = line.split(" ");
                String hex = fields[0].equals("-") ? "" : fields[0];
                byte[] key = new byte[hex.length() / 2];
                for (int i = 0; i < key.length; i++) {
                    key[i] = (byte) Integer.parseInt(hex, 2 * i, 2 * i + 2, 16);
                }
                V128 expected = new V128(Long.parseUnsignedLong(fields[1], 16),
                                         Long.parseUnsignedLong(fields[2], 16));
                Assertions.assertEquals(expected, Hash.hash128(key), fields[0]);
            }
        }
    }
}
