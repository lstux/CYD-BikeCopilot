package io.github.lstux.blecompanion

import io.github.lstux.blecompanion.proto.BikeProto
import io.github.lstux.blecompanion.proto.WeatherCalc
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL

/**
 * Prévisions Open-Meteo (gratuit, sans clé, pour un usage non commercial) : conditions actuelles et pluie des 6 heures
 * à venir, résumées pour la carte. Appel réseau hors du fil principal ; null en cas d'échec (pas de réseau…).
 */
object WeatherClient {
    suspend fun fetch(lat: Double, lon: Double): BikeProto.Weather? = withContext(Dispatchers.IO) {
        try {
            val c = URL(WeatherCalc.url(lat, lon)).openConnection() as HttpURLConnection
            c.connectTimeout = 8000
            c.readTimeout = 8000
            c.setRequestProperty("User-Agent", "BLE-Companion (BikeCopilot)")
            val body = try {
                if (c.responseCode != 200) return@withContext null
                c.inputStream.bufferedReader().use { it.readText() }
            } finally {
                c.disconnect()
            }
            val j = JSONObject(body)
            val cur = j.getJSONObject("current")
            val h = j.optJSONObject("hourly")
            val prob = ints(h?.optJSONArray("precipitation_probability"))
            val mm = doubles(h?.optJSONArray("precipitation"))
            BikeProto.Weather(
                tempC = cur.getDouble("temperature_2m"),
                code = cur.optInt("weather_code", 0),
                windKmh = cur.optDouble("wind_speed_10m", 0.0),
                gustKmh = cur.optDouble("wind_gusts_10m", 0.0),
                windFromDeg = cur.optDouble("wind_direction_10m", 0.0),
                rainProb = WeatherCalc.rainProb3h(prob),
                rainInH = WeatherCalc.rainInHours(prob, mm),
            )
        } catch (_: Exception) {
            null
        }
    }

    private fun ints(a: JSONArray?): List<Int?> =
        if (a == null) emptyList() else (0 until a.length()).map { if (a.isNull(it)) null else a.optInt(it) }

    private fun doubles(a: JSONArray?): List<Double?> =
        if (a == null) emptyList() else (0 until a.length()).map { if (a.isNull(it)) null else a.optDouble(it) }
}
