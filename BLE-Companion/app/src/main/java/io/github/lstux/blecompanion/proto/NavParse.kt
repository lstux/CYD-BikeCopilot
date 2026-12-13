package io.github.lstux.blecompanion.proto

/**
 * Guidage de Google Maps, lu dans sa notification permanente (pas d'API publique) :
 *  - titre : « 200 m - Rue de Rivoli » (distance, puis consigne ou rue), ou seulement la consigne ;
 *  - texte : la ligne d'arrivée (« Bastille - 22:48 arrivée prévue »…) ;
 *  - grande icône : la flèche du prochain virage, envoyée telle quelle à la carte (32 x 32, 1 bit par point).
 * Fonctions pures (testées sans Android).
 */
object NavParse {
    /** Distance et consigne d'un titre ; distance vide si le titre n'en commence pas par une. */
    data class Title(val dist: String, val instr: String)

    private val DIST = Regex("""^\s*(\d+(?:[.,]\d+)?)\s*(m|km|ft|yd|mi)\b\s*(?:[-–—·]\s*)?(.*)$""", RegexOption.IGNORE_CASE)

    fun parseTitle(title: String): Title {
        val t = title.replace(' ', ' ').replace(' ', ' ').trim()
        val m = DIST.find(t) ?: return Title("", t)
        val (num, unit, rest) = m.destructured
        return Title("$num ${unit.lowercase()}", rest.trim())
    }

    /**
     * Flèche 32 x 32 (pixels ARGB, ligne par ligne) -> 128 octets, bit de poids fort = point de gauche.
     * Point allumé : opaque (alpha > 50 %) et, si l'image n'a pas de transparence, différent du fond (coin haut-gauche).
     */
    fun packIcon(argb: IntArray, size: Int = BikeProto.NAV_ICON): ByteArray {
        require(argb.size == size * size)
        val out = ByteArray(size * size / 8)
        val transparent = argb.any { (it ushr 24) < 128 }
        val bgLum = lum(argb[0])
        for (i in argb.indices) {
            val p = argb[i]
            val on = if (transparent) (p ushr 24) >= 128 else kotlin.math.abs(lum(p) - bgLum) > 64
            if (on) out[i / 8] = (out[i / 8].toInt() or (0x80 ushr (i % 8))).toByte()
        }
        return out
    }

    private fun lum(p: Int) = (((p shr 16) and 0xFF) * 3 + ((p shr 8) and 0xFF) * 6 + (p and 0xFF)) / 10

    /** N° d'icône (16 bits, jamais 0) : la carte ne redemande rien, le téléphone n'envoie une icône que si elle change. */
    fun iconId(bits: ByteArray): Int {
        var h = 0x811C9DC5.toInt()
        for (b in bits) h = (h xor (b.toInt() and 0xFF)) * 0x01000193
        val id = (h xor (h ushr 16)) and 0xFFFF
        return if (id == 0) 1 else id
    }
}
