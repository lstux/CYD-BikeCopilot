package io.github.lstux.blecompanion.proto

/**
 * Résumé de la prévision Open-Meteo pour la carte : de la pluie à venir, on ne garde que
 * la probabilité maximale sur 3 h et le nombre d'heures avant la première heure pluvieuse.
 * Les tableaux horaires commencent à l'heure en cours (requête avec forecast_hours).
 */
object WeatherCalc {
    /** Heure « pluvieuse » : probabilité ≥ 50 %, ou au moins 0,2 mm prévus. */
    fun rainy(prob: Int?, mm: Double?) = (prob ?: 0) >= 50 || (mm ?: 0.0) >= 0.2

    fun rainProb3h(prob: List<Int?>): Int? = prob.take(3).filterNotNull().maxOrNull()

    fun rainInHours(prob: List<Int?>, mm: List<Double?>): Int? {
        val n = maxOf(prob.size, mm.size).coerceAtMost(6)
        for (i in 0 until n) if (rainy(prob.getOrNull(i), mm.getOrNull(i))) return i
        return null
    }

    /** Adresse de la requête (position arrondie à 0,01° : le résultat est le même et le cache du service sert mieux). */
    fun url(lat: Double, lon: Double): String =
        String.format(
            java.util.Locale.US,
            "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f" +
                "&current=temperature_2m,weather_code,wind_speed_10m,wind_direction_10m,wind_gusts_10m" +
                "&hourly=precipitation_probability,precipitation&forecast_hours=6&timezone=auto",
            lat, lon,
        )
}
