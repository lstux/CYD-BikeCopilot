package io.github.lstux.blecompanion.proto

import java.net.URLDecoder

/**
 * Trouver un lieu (coordonnées + nom) dans ce que d'autres applis partagent :
 *  - une adresse `geo:` (OsmAnd, Organic Maps, Contacts…) : `geo:48.85,2.29?q=48.85,2.29(Tour Eiffel)` ;
 *  - un lien de carte (Google Maps, OpenStreetMap, Apple Plans…) une fois les redirections suivies ;
 *  - des coordonnées écrites dans le texte : `48.8584, 2.2945`.
 *
 * Pur Kotlin, sans Android ni réseau : testé sur PC (GeoParseTest). Le suivi des liens courts
 * (maps.app.goo.gl…) est fait par l'appli (PlaceResolver), qui repasse ensuite chaque adresse ici.
 */
object GeoParse {
    data class Place(val name: String, val lat: Double, val lon: Double)

    private const val NUM = "(-?\\d{1,3}(?:\\.\\d+)?)"

    // Dans l'ordre de confiance : coordonnées exactes du lieu, puis paramètres, puis centre de la carte.
    private val URL_PATTERNS = listOf(
        Regex("!3d$NUM!4d$NUM"),                                           // Google : lieu exact
        Regex("[?&](?:q|query|ll|destination|daddr|sll|center|dest)=$NUM[\\s+]*,[\\s+]*$NUM"),
        Regex("[?&]mlat=$NUM&mlon=$NUM"),                                    // OpenStreetMap : marqueur
        Regex("#map=\\d+(?:\\.\\d+)?/$NUM/$NUM"),                            // OpenStreetMap : vue
        Regex("@$NUM,$NUM"),                                                 // Google : centre de la carte
    )
    private val TEXT_COORDS = Regex("(?<![\\d.])$NUM\\s*[,;]\\s*$NUM(?![\\d.])")
    private val URL = Regex("https?://\\S+")

    private fun valid(lat: Double, lon: Double) =
        lat in -90.0..90.0 && lon in -180.0..180.0 && !(lat == 0.0 && lon == 0.0)

    private fun decode(s: String): String = try {
        URLDecoder.decode(URLDecoder.decode(s.replace("+", "%2B"), "UTF-8"), "UTF-8")
    } catch (_: IllegalArgumentException) {
        s
    }

    /** Coordonnées dans une adresse web (lien de carte). */
    fun coordsInUrl(url: String): Pair<Double, Double>? {
        val u = decode(url)
        for (re in URL_PATTERNS) {
            for (m in re.findAll(u)) {
                val lat = m.groupValues[1].toDoubleOrNull() ?: continue
                val lon = m.groupValues[2].toDoubleOrNull() ?: continue
                if (valid(lat, lon)) return lat to lon
            }
        }
        return null
    }

    /** Coordonnées écrites dans du texte (hors liens). */
    fun coordsInText(text: String): Pair<Double, Double>? {
        val plain = URL.replace(text, " ")
        for (m in TEXT_COORDS.findAll(plain)) {
            val lat = m.groupValues[1].toDoubleOrNull() ?: continue
            val lon = m.groupValues[2].toDoubleOrNull() ?: continue
            // deux décimales au moins : « 12, 3 » dans une adresse n'est pas une position
            if (!m.groupValues[1].contains('.') || !m.groupValues[2].contains('.')) continue
            if (valid(lat, lon)) return lat to lon
        }
        return null
    }

    /** `geo:lat,lon?q=lat,lon(Nom)` ; `null` si l'adresse ne contient pas de coordonnées (ex. `geo:0,0?q=adresse`). */
    fun fromGeoUri(uri: String): Place? {
        if (!uri.startsWith("geo:", ignoreCase = true)) return null
        val u = decode(uri.substring(4))
        val label = Regex("\\(([^)]*)\\)").find(u)?.groupValues?.get(1)?.trim().orEmpty()
        val q = Regex("[?&]q=$NUM[\\s+]*,[\\s+]*$NUM").find(u)
        val head = Regex("^$NUM,$NUM").find(u)
        for (m in listOfNotNull(q, head)) {
            val lat = m.groupValues[1].toDouble()
            val lon = m.groupValues[2].toDouble()
            if (valid(lat, lon)) return Place(label, lat, lon)
        }
        return null
    }

    /** Adresse texte d'un `geo:0,0?q=adresse` (à géocoder), sinon `null`. */
    fun geoUriQuery(uri: String): String? {
        if (!uri.startsWith("geo:", ignoreCase = true)) return null
        val q = Regex("[?&]q=([^&]+)").find(decode(uri.substring(4)))?.groupValues?.get(1)?.trim()
        return q?.takeIf { it.isNotEmpty() && coordsInText(it) == null }
    }

    /** Liens présents dans un texte partagé. */
    fun urls(text: String): List<String> = URL.findAll(text).map { it.value.trimEnd('.', ',', ')', ']') }.toList()

    /**
     * Nom probable d'un lieu dans un texte partagé : la première ligne qui n'est ni un lien ni des coordonnées
     * (Google Maps partage « Nom\nAdresse\nlien »), sinon le nom dans un lien Google (« /place/Nom/ »).
     */
    fun nameFromShare(text: String, urls: List<String> = urls(text)): String {
        val line = text.lines().map { it.trim() }.firstOrNull { l ->
            l.isNotEmpty() && URL.find(l) == null && coordsInText(l) == null
        }
        if (line != null) return line.removePrefix("\"").removeSuffix("\"").take(60)
        for (u in urls) {
            val m = Regex("/place/([^/@?]+)").find(decode(u)) ?: continue
            return m.groupValues[1].replace('+', ' ').trim()
        }
        return ""
    }

    /** Lignes d'adresse d'un texte partagé (pour le géocodage quand aucune coordonnée n'est trouvée). */
    fun addressLines(text: String): List<String> =
        text.lines().map { it.trim() }.filter { it.isNotEmpty() && URL.find(it) == null }
}
