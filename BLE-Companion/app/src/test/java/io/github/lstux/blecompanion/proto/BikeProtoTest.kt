package io.github.lstux.blecompanion.proto

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** Mêmes vecteurs que common/ble/PROTOCOL.md et common/tools/ble_proto_test.cpp. */
class BikeProtoTest {
    private fun hex(s: String) = s.trim().split(" ").map { it.toInt(16).toByte() }.toByteArray()

    @Test
    fun gpsFixComplet() {
        val fix = BikeProto.GpsFix(
            latDeg = 48.8566, lonDeg = 2.3522,
            speedKmh = 23.4, courseDeg = 187.5, altitudeM = 35.0, accuracyM = 6.0,
            satellites = 12, utcSeconds = 1792578907L, // 2026-10-21 10:35:07 UTC
        )
        assertArrayEquals(
            hex("01 14 f0 ec 1e 1d d0 ea 66 01 ea 00 53 07 23 00 06 0c 5b 95 d8 6a"),
            BikeProto.encodeGpsFix(fix),
        )
    }

    @Test
    fun gpsFixToutInconnu() {
        val fix = BikeProto.GpsFix(latDeg = 48.8566, lonDeg = 2.3522)
        assertArrayEquals(
            hex("01 14 f0 ec 1e 1d d0 ea 66 01 ff ff ff ff 00 80 ff 00 00 00 00 00"),
            BikeProto.encodeGpsFix(fix),
        )
    }

    @Test
    fun valeursLimitesEtCapNegatif() {
        val m = BikeProto.encodeGpsFix(
            BikeProto.GpsFix(0.0, 0.0, speedKmh = 1e6, courseDeg = -90.0, altitudeM = 99999.0, accuracyM = 1000.0, satellites = 999),
        )
        // vitesse saturée à 0xFFFE ; cap -90° → 270,0° = 2700 = 0x0A8C ; altitude saturée à 32767 ;
        // précision saturée à 254 ; satellites saturés à 255
        assertArrayEquals(hex("01 14 00 00 00 00 00 00 00 00 fe ff 8c 0a ff 7f fe ff 00 00 00 00"), m)
    }

    @Test
    fun deviceInfo() {
        val info = BikeProto.parseDeviceInfo(hex("01 00 02 01 01"))
        assertNotNull(info)
        assertEquals(1, info!!.major)
        assertEquals("LilyGO T4", info.boardName)
        assertTrue(info.accepts(BikeProto.MSG_GPS_FIX))
        assertNull(BikeProto.parseDeviceInfo(hex("01 00 02")))       // trop court
        assertNull(BikeProto.parseDeviceInfo(hex("01 00 02 02 01"))) // annonce 2 types, un seul présent
    }

    // ------------------------------------------------------------ v1.1 (mêmes vecteurs que ble_proto_test.cpp)

    @Test
    fun destination() {
        assertArrayEquals(
            hex("02 13 f0 ec 1e 1d d0 ea 66 01 54 6f 75 72 20 45 69 66 66 65 6c"),
            BikeProto.encodeDest(48.8566, 2.3522, "Tour Eiffel"),
        )
    }

    @Test
    fun nomCoupeSansCasserUnCaractere() {
        val b = BikeProto.nameBytes("é".repeat(20)) // 40 octets
        assertEquals(32, b.size)
        assertEquals("é".repeat(16), String(b, Charsets.UTF_8))
        assertEquals(31, BikeProto.nameBytes("a" + "é".repeat(20)).size) // pas de demi-caractère
        assertEquals("A B", String(BikeProto.nameBytes("A\nB"), Charsets.UTF_8))
    }

    @Test
    fun lieux() {
        assertArrayEquals(
            hex("04 10 01 03 f0 ec 1e 1d d0 ea 66 01 42 6f 75 6c 6f 74"),
            BikeProto.encodePlace(1, 3, 48.8566, 2.3522, "Boulot"),
        )
        assertArrayEquals(hex("04 02 00 00"), BikeProto.encodePlace(0, 0, 0.0, 0.0, ""))
    }

    @Test
    fun fichier() {
        val crc = java.util.zip.CRC32().apply { update("123456789".toByteArray()) }.value
        assertEquals(0xCBF43926L, crc)
        val begin = BikeProto.encodeFileBegin(7, 10000, crc, "Loire")
        assertArrayEquals(hex("05 0f 07 01 10 27 00 00 26 39 f4 cb 4c 6f 69 72 65"), begin)
        val data = "abc".toByteArray()
        assertArrayEquals(hex("06 08 07 10 00 00 00 61 62 63"), BikeProto.encodeFileData(7, 16, data, 0, 3))
        assertArrayEquals(hex("07 01 07"), BikeProto.encodeFileEnd(7))
        assertEquals(237, BikeProto.fileChunkSize(247))
        val ack = BikeProto.parseFileAck(hex("40 02 07 02"))
        assertNotNull(ack)
        assertEquals(7, ack!!.id)
        assertEquals(2, ack.status)
        assertNull(BikeProto.parseFileAck(hex("41 02 07 02")))
    }

    @Test
    fun wifi() {
        assertArrayEquals(hex("08 0b 04 4d 61 69 73 73 65 63 72 65 74"), BikeProto.encodeWifi("Mais", "secret")!!)
        assertArrayEquals(hex("08 04 03 42 6f 78"), BikeProto.encodeWifi("Box", "")!!)
        assertNull(BikeProto.encodeWifi("", "x"))
        assertNull(BikeProto.encodeWifi("a".repeat(33), "x"))
        assertTrue(BikeProto.isWifiAck(hex("41 01 00")))
    }

    @Test
    fun notificationsEtAppels() {
        assertArrayEquals(
            hex("09 28 34 12 01 08 4d 65 73 73 61 67 65 73 04 4c c3 a9 61 4f 6e 20 73 65 20 72 65 74 72 6f 75 76 65 20 c3 a0 20 31 38 68 20 3f"),
            BikeProto.encodeNotify(0x1234, BikeProto.NOTIF_MESSAGE, "Messages", "Léa", "On se retrouve à 18h ?"),
        )
        assertArrayEquals(hex("0a 05 01 4c c3 a9 61"), BikeProto.encodeCall(BikeProto.CALL_RINGING, "Léa"))
        assertArrayEquals(hex("0a 01 00"), BikeProto.encodeCall(BikeProto.CALL_IDLE, ""))
        assertArrayEquals(
            hex("0b 14 00 02 05 4d 61 6d 61 6e 2b 33 33 36 31 32 33 34 35 36 37 38"),
            BikeProto.encodeContact(0, 2, "Maman", "+33612345678"),
        )
        assertArrayEquals(hex("0b 02 00 00"), BikeProto.encodeContact(0, 0, "", ""))
        val a = BikeProto.parseCallAction(hex("42 02 03 01"))
        assertNotNull(a)
        assertEquals(BikeProto.ACT_DIAL, a!!.action)
        assertEquals(1, a.index)
        assertNull(BikeProto.parseCallAction(hex("40 02 03 01")))
    }
}
