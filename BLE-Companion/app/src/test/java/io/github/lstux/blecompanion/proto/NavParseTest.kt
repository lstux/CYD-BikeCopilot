package io.github.lstux.blecompanion.proto

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Test

class NavParseTest {
    private fun hex(s: String) = s.split(' ').filter { it.isNotEmpty() }.map { it.toInt(16).toByte() }.toByteArray()

    @Test
    fun titres() {
        assertEquals(NavParse.Title("200 m", "Rue de Rivoli"), NavParse.parseTitle("200 m - Rue de Rivoli"))
        assertEquals(NavParse.Title("1,2 km", "Avenue Foch"), NavParse.parseTitle("1,2 km – Avenue Foch"))
        assertEquals(NavParse.Title("0 yd", "High St"), NavParse.parseTitle("0 yd - High St"))
        assertEquals(NavParse.Title("", "Tournez à droite"), NavParse.parseTitle("Tournez à droite"))
        assertEquals(NavParse.Title("50 m", ""), NavParse.parseTitle("50 m"))
        // « 3 mairies » ne commence pas par une unité de distance
        assertEquals(NavParse.Title("", "3 mairies"), NavParse.parseTitle("3 mairies"))
    }

    @Test
    fun icone() {
        val px = IntArray(32 * 32) // transparent
        px[0] = 0xFFFFFFFF.toInt() // point en haut à gauche
        px[32 * 31 + 31] = 0xFF00A0FF.toInt() // point en bas à droite
        val b = NavParse.packIcon(px)
        assertEquals(128, b.size)
        assertEquals(0x80.toByte(), b[0])
        assertEquals(0x01.toByte(), b[127])
        // image opaque : fond noir, point blanc
        val op = IntArray(32 * 32) { 0xFF000000.toInt() }
        op[9] = 0xFFFFFFFF.toInt()
        assertEquals(0x40.toByte(), NavParse.packIcon(op)[1])
        assertNotEquals(0, NavParse.iconId(b))
        assertNotEquals(NavParse.iconId(b), NavParse.iconId(NavParse.packIcon(op)))
    }

    @Test
    fun messages() {
        assertArrayEquals(
            hex("0c 18 01 02 01 05 32 30 30 20 6d 09 52 75 65 20 48 61 75 74 65 32 32 3a 33 30"),
            BikeProto.encodeNav(0x0102, "200 m", "Rue Haute", "22:30"),
        )
        assertArrayEquals(hex("0c 01 00"), BikeProto.encodeNavStop())
        val ic = BikeProto.encodeNavIcon(0x0102, ByteArray(128).also { it[0] = 0x80.toByte() })
        assertEquals(133, ic.size)
        assertArrayEquals(hex("0d 83 02 01 20 80"), ic.copyOfRange(0, 6))
        assertArrayEquals(hex("0e 02 36 01"), BikeProto.encodePhoneStatus(54, true))
        assertArrayEquals(hex("0e 02 ff 00"), BikeProto.encodePhoneStatus(-1, false))
    }
}
