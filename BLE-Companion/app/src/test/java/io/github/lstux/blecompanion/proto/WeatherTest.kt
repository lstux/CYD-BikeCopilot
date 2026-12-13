package io.github.lstux.blecompanion.proto

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class WeatherTest {
    private fun hex(s: String) = s.split(' ').filter { it.isNotEmpty() }.map { it.toInt(16).toByte() }.toByteArray()

    @Test
    fun message() {
        val w = BikeProto.Weather(-2.5, 61, 18.2, 31.6, 225.0, 80, 1)
        assertArrayEquals(hex("10 0b 00 e7 ff 3d 12 20 e1 00 50 01 00"), BikeProto.encodeWeather(BikeProto.WX_HERE, w))
        val dry = BikeProto.Weather(21.0, 0, 3.0, 5.0, -10.0, null, null)
        assertArrayEquals(hex("10 0b 01 d2 00 00 03 05 5e 01 ff ff 00"), BikeProto.encodeWeather(BikeProto.WX_DEST, dry))
    }

    @Test
    fun demande() {
        val r = BikeProto.parseWeatherReq(hex("44 08 f0 ec 1e 1d d0 ea 66 01"))!!
        assertEquals(48.8566, r.first, 1e-6)
        assertEquals(2.3522, r.second, 1e-6)
        assertNull(BikeProto.parseWeatherReq(hex("43 08 f0 ec 1e 1d d0 ea 66 01")))
    }

    @Test
    fun pluie() {
        assertEquals(1, WeatherCalc.rainInHours(listOf(10, 60, 90), listOf(0.0, 0.0, 1.0)))
        assertEquals(0, WeatherCalc.rainInHours(listOf(20, null), listOf(0.4, 0.0)))
        assertNull(WeatherCalc.rainInHours(listOf(10, 20, 30, 40, 10, 0, 90), listOf()))
        assertEquals(60, WeatherCalc.rainProb3h(listOf(10, 60, null, 95)))
        assertNull(WeatherCalc.rainProb3h(listOf()))
        assertTrue(WeatherCalc.url(48.85661, 2.35222).contains("latitude=48.86&longitude=2.35"))
    }

    @Test
    fun securite() {
        assertTrue(BikeProto.isWifiAck(hex("41 01 00")))
        assertEquals(BikeProto.WIFI_ACK_NEED_PAIRING, BikeProto.wifiAckStatus(hex("41 01 02")))
        assertTrue(!BikeProto.isWifiAck(hex("41 01 02")))
        assertNull(BikeProto.wifiAckStatus(hex("40 02 07 02")))
        assertTrue(BikeProto.isPairRequired(hex("45 00")))
        assertTrue(!BikeProto.isPairRequired(hex("44 00")))
    }
}
