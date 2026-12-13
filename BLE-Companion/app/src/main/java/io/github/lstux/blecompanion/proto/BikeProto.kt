package io.github.lstux.blecompanion.proto

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.UUID
import kotlin.math.ceil
import kotlin.math.roundToInt
import kotlin.math.roundToLong

/**
 * Protocole BLE BikeCopilot v1 — côté téléphone.
 * Spécification : common/ble/PROTOCOL.md (à la racine du dépôt). Le décodage côté carte est dans common/src/ble_proto.h.
 *
 * Ce fichier n'utilise AUCUNE classe Android : il se teste sur un simple PC (voir BikeProtoTest).
 */
object BikeProto {
    val SERVICE_UUID: UUID = UUID.fromString("0a2b0001-ec15-422d-8e42-7dfd3f9bff50")
    val INFO_UUID: UUID = UUID.fromString("0a2b0002-ec15-422d-8e42-7dfd3f9bff50")
    val FEED_UUID: UUID = UUID.fromString("0a2b0003-ec15-422d-8e42-7dfd3f9bff50")
    val EVENT_UUID: UUID = UUID.fromString("0a2b0004-ec15-422d-8e42-7dfd3f9bff50") // notifications de la carte
    /** Descripteur standard qui active les notifications d'une caractéristique. */
    val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

    const val MAJOR = 1
    const val MSG_GPS_FIX = 0x01
    const val MSG_DEST = 0x02
    const val MSG_PLACE = 0x04
    const val MSG_FILE_BEGIN = 0x05
    const val MSG_FILE_DATA = 0x06
    const val MSG_FILE_END = 0x07
    const val MSG_WIFI = 0x08
    const val MSG_NOTIFY = 0x09
    const val MSG_CALL = 0x0A
    const val MSG_CONTACT = 0x0B
    const val MSG_NAV = 0x0C
    const val MSG_NAV_ICON = 0x0D
    const val MSG_PHONE_STATUS = 0x0E
    const val MSG_MEDIA = 0x0F
    const val MSG_WEATHER = 0x10
    const val EVT_WEATHER_REQ = 0x44
    const val EVT_PAIR_REQUIRED = 0x45
    const val WIFI_ACK_OK = 0
    const val WIFI_ACK_NEED_PAIRING = 2
    const val WX_HERE = 0
    const val WX_DEST = 1
    const val EVT_MEDIA_ACTION = 0x43
    const val MEDIA_NONE = 0
    const val MEDIA_PAUSED = 1
    const val MEDIA_PLAYING = 2
    const val MEDIA_PLAYPAUSE = 1
    const val MEDIA_NEXT = 2
    const val MEDIA_PREV = 3
    const val NAV_ICON = 32 // côté de la flèche de guidage, en points
    const val EVT_CALL_ACTION = 0x42
    const val NOTIF_MESSAGE = 1
    const val NOTIF_OTHER = 2
    const val NOTIF_MISSED_CALL = 3
    const val CALL_IDLE = 0
    const val CALL_RINGING = 1
    const val CALL_ACTIVE = 2
    const val ACT_ANSWER = 1
    const val ACT_REJECT = 2 // refuser ou raccrocher
    const val ACT_DIAL = 3
    const val EVT_FILE_ACK = 0x40
    const val EVT_WIFI_ACK = 0x41
    const val FILE_ROUTE = 1
    const val NAME_MAX = 32          // octets UTF-8 d'un nom
    const val FILE_MAX = 1024 * 1024 // 1 Mo, comme BLE_FILE_MAX côté carte

    /** MTU demandée à la connexion, et minimum acceptable (22 octets de message + 3 d'en-tête ATT). */
    const val REQUESTED_MTU = 247
    const val MIN_MTU = 25

    private const val GPS_PAYLOAD_LEN = 20

    /** Une position du téléphone. `null` = inconnu. */
    class GpsFix(
        val latDeg: Double,
        val lonDeg: Double,
        val speedKmh: Double? = null,
        val courseDeg: Double? = null,
        val altitudeM: Double? = null,
        val accuracyM: Double? = null,
        val satellites: Int = 0,
        /** Secondes Unix UTC ; 0 = inconnu. */
        val utcSeconds: Long = 0,
    )

    /** Message GPS_FIX complet (en-tête de 2 octets + 20 octets), prêt à être écrit dans la caractéristique Feed. */
    fun encodeGpsFix(fix: GpsFix): ByteArray {
        val b = ByteBuffer.allocate(2 + GPS_PAYLOAD_LEN).order(ByteOrder.LITTLE_ENDIAN)
        b.put(MSG_GPS_FIX.toByte())
        b.put(GPS_PAYLOAD_LEN.toByte())
        b.putInt((fix.latDeg * 1e7).roundToLong().toInt())
        b.putInt((fix.lonDeg * 1e7).roundToLong().toInt())

        // vitesse en 0,1 km/h (0xFFFF = inconnue)
        val speed = fix.speedKmh?.let { (it * 10).roundToInt().coerceIn(0, 0xFFFE) } ?: 0xFFFF
        b.putShort(speed.toShort())

        // cap en 0,1 ° dans 0..3599 (0xFFFF = inconnu)
        val course = fix.courseDeg?.let { (((it % 360.0) + 360.0) % 360.0 * 10).roundToInt() % 3600 } ?: 0xFFFF
        b.putShort(course.toShort())

        // altitude en mètres (-32768 = inconnue)
        val alt = fix.altitudeM?.let { it.roundToInt().coerceIn(-32767, 32767) } ?: -32768
        b.putShort(alt.toShort())

        // précision en mètres, arrondie vers le haut (255 = inconnue)
        val acc = fix.accuracyM?.let { ceil(it).toInt().coerceIn(0, 254) } ?: 255
        b.put(acc.toByte())

        b.put(fix.satellites.coerceIn(0, 255).toByte())
        b.putInt((fix.utcSeconds and 0xFFFFFFFFL).toInt())
        return b.array()
    }

    /** Contenu de la caractéristique Device Info. */
    class DeviceInfo(val major: Int, val minor: Int, val board: Int, val feeds: Set<Int>) {
        fun accepts(type: Int) = type in feeds
        val boardName: String
            get() = when (board) {
                1 -> "CYD"
                2 -> "LilyGO T4"
                3 -> "Waveshare C6"
                4 -> "ONX2432G028"
                else -> "carte inconnue"
            }
    }

    /** `null` si la valeur est trop courte pour être une Device Info valide. */
    fun parseDeviceInfo(v: ByteArray): DeviceInfo? {
        if (v.size < 4) return null
        val n = v[3].toInt() and 0xFF
        if (v.size < 4 + n) return null
        val feeds = (0 until n).map { v[4 + it].toInt() and 0xFF }.toSet()
        return DeviceInfo(v[0].toInt() and 0xFF, v[1].toInt() and 0xFF, v[2].toInt() and 0xFF, feeds)
    }

    // ------------------------------------------------------------ v1.1 : destinations, lieux, fichiers

    /** Nom en UTF-8, coupé à [max] octets sans couper un caractère. */
    fun nameBytes(name: String, max: Int = NAME_MAX): ByteArray {
        val b = name.replace(Regex("[\\r\\n\\t]+"), " ").trim().toByteArray(Charsets.UTF_8)
        if (b.size <= max) return b
        var n = max
        while (n > 0 && (b[n].toInt() and 0xC0) == 0x80) n-- // b[n] est la suite d'un caractère : on recule
        return b.copyOf(n)
    }

    private fun message(type: Int, payload: ByteArray): ByteArray {
        require(payload.size <= 255) { "message trop long" }
        return byteArrayOf(type.toByte(), payload.size.toByte()) + payload
    }

    private fun latLon(lat: Double, lon: Double): ByteArray =
        ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN)
            .putInt((lat * 1e7).roundToLong().toInt())
            .putInt((lon * 1e7).roundToLong().toInt())
            .array()

    /** DEST : aller à ce point. */
    fun encodeDest(lat: Double, lon: Double, name: String): ByteArray =
        message(MSG_DEST, latLon(lat, lon) + nameBytes(name))

    /** PLACE : un lieu de la liste ([index] sur [count]). count = 0 : liste vide. */
    fun encodePlace(index: Int, count: Int, lat: Double, lon: Double, name: String): ByteArray =
        if (count == 0) message(MSG_PLACE, byteArrayOf(0, 0))
        else message(MSG_PLACE, byteArrayOf(index.toByte(), count.toByte()) + latLon(lat, lon) + nameBytes(name))

    /** FILE_BEGIN : numéro, nature, taille, CRC-32 (java.util.zip.CRC32), nom. */
    fun encodeFileBegin(id: Int, size: Int, crc: Long, name: String, kind: Int = FILE_ROUTE): ByteArray {
        val b = ByteBuffer.allocate(10).order(ByteOrder.LITTLE_ENDIAN)
        b.put(id.toByte()).put(kind.toByte()).putInt(size).putInt((crc and 0xFFFFFFFFL).toInt())
        return message(MSG_FILE_BEGIN, b.array() + nameBytes(name))
    }

    /** Octets de fichier par message FILE_DATA pour une MTU donnée (en-tête ATT 3 + message 2 + numéro et position 5). */
    fun fileChunkSize(mtu: Int): Int = (mtu - 3 - 2 - 5).coerceIn(10, 240)

    fun encodeFileData(id: Int, offset: Int, data: ByteArray, from: Int, len: Int): ByteArray {
        val b = ByteBuffer.allocate(5 + len).order(ByteOrder.LITTLE_ENDIAN)
        b.put(id.toByte()).putInt(offset).put(data, from, len)
        return message(MSG_FILE_DATA, b.array())
    }

    fun encodeFileEnd(id: Int): ByteArray = message(MSG_FILE_END, byteArrayOf(id.toByte()))

    /** Réponse de la carte à un fichier. status : 0 reçu, sinon voir [fileStatusText]. */
    class FileAck(val id: Int, val status: Int)

    /** Message reçu sur Event ; `null` si ce n'est pas un FILE_ACK complet. */
    fun parseFileAck(v: ByteArray): FileAck? {
        if (v.size < 4 || (v[0].toInt() and 0xFF) != EVT_FILE_ACK || (v[1].toInt() and 0xFF) < 2) return null
        return FileAck(v[2].toInt() and 0xFF, v[3].toInt() and 0xFF)
    }

    /** WIFI : réseau à utiliser par la carte (nom 1..32 octets, mot de passe 0..64 octets). `null` si trop long. */
    fun encodeWifi(ssid: String, password: String): ByteArray? {
        val s = ssid.toByteArray(Charsets.UTF_8)
        val p = password.toByteArray(Charsets.UTF_8)
        if (s.isEmpty() || s.size > 32 || p.size > 64) return null
        return message(MSG_WIFI, byteArrayOf(s.size.toByte()) + s + p)
    }

    /** true si c'est l'accusé « réseau Wi-Fi enregistré ». */
    fun isWifiAck(v: ByteArray): Boolean = wifiAckStatus(v) == WIFI_ACK_OK

    /** Réponse WIFI_ACK : WIFI_ACK_OK, WIFI_ACK_NEED_PAIRING (liaison non chiffrée)… ; null si ce n'en est pas une. */
    fun wifiAckStatus(v: ByteArray): Int? =
        if (v.size >= 3 && (v[0].toInt() and 0xFF) == EVT_WIFI_ACK) v[2].toInt() and 0xFF else null

    /** La carte a ignoré un message : appairage obligatoire (liaison non chiffrée). */
    fun isPairRequired(v: ByteArray): Boolean = v.size >= 2 && (v[0].toInt() and 0xFF) == EVT_PAIR_REQUIRED

    fun fileStatusText(status: Int): String = when (status) {
        0 -> "reçue"
        1 -> "pas de carte SD"
        2 -> "contenu abîmé (CRC)"
        3 -> "écriture impossible"
        4 -> "fichier trop gros"
        5 -> "transfert interrompu"
        else -> "erreur $status"
    }

    // ------------------------------------------------------------ v1.2 : notifications, appels, favoris

    private fun field(text: String, max: Int): ByteArray {
        val b = nameBytes(text, max)
        return byteArrayOf(b.size.toByte()) + b
    }

    /** NOTIFY : id, nature (NOTIF_*), appli (20 octets), expéditeur (32), texte (120). */
    fun encodeNotify(id: Int, kind: Int, app: String, title: String, text: String): ByteArray {
        val head = byteArrayOf((id and 0xFF).toByte(), ((id shr 8) and 0xFF).toByte(), kind.toByte())
        return message(MSG_NOTIFY, head + field(app, 20) + field(title, 32) + nameBytes(text, 120))
    }

    /** CALL : état (CALL_*) et nom de l'interlocuteur (32 octets). */
    fun encodeCall(state: Int, name: String): ByteArray = message(MSG_CALL, byteArrayOf(state.toByte()) + nameBytes(name, 32))

    /** CONTACT : favori [index] sur [count] ; count = 0 : liste vide. */
    fun encodeContact(index: Int, count: Int, name: String, number: String): ByteArray =
        if (count == 0) message(MSG_CONTACT, byteArrayOf(0, 0))
        else message(MSG_CONTACT, byteArrayOf(index.toByte(), count.toByte()) + field(name, 24) + nameBytes(number, 20))

    /** Demande de la carte (Event) : action (ACT_*) et index du favori. */
    class CallAction(val action: Int, val index: Int)

    fun parseCallAction(v: ByteArray): CallAction? {
        if (v.size < 4 || (v[0].toInt() and 0xFF) != EVT_CALL_ACTION || (v[1].toInt() and 0xFF) < 2) return null
        return CallAction(v[2].toInt() and 0xFF, v[3].toInt() and 0xFF)
    }

    // ------------------------------------------------------------ v1.3 : guidage, état du téléphone

    /** NAV en cours : n° d'icône (0 : aucune), distance (12 octets), consigne (64), arrivée (40, jusqu'à la fin). */
    fun encodeNav(iconId: Int, dist: String, instr: String, info: String): ByteArray =
        message(
            MSG_NAV,
            byteArrayOf(1, (iconId and 0xFF).toByte(), ((iconId shr 8) and 0xFF).toByte()) +
                field(dist, 12) + field(instr, 64) + nameBytes(info, 40),
        )

    /** NAV : fin du guidage. */
    fun encodeNavStop(): ByteArray = message(MSG_NAV, byteArrayOf(0))

    /** NAV_ICON : n° (non nul), côté (32), 128 octets (voir NavParse.packIcon). */
    fun encodeNavIcon(iconId: Int, bits: ByteArray): ByteArray {
        require(iconId != 0 && bits.size == NAV_ICON * NAV_ICON / 8)
        return message(MSG_NAV_ICON, byteArrayOf((iconId and 0xFF).toByte(), ((iconId shr 8) and 0xFF).toByte(), NAV_ICON.toByte()) + bits)
    }

    /** PHONE_STATUS : batterie (0…100, ou -1 inconnue), en charge. */
    fun encodePhoneStatus(battery: Int, charging: Boolean): ByteArray =
        message(MSG_PHONE_STATUS, byteArrayOf((if (battery in 0..100) battery else 255).toByte(), (if (charging) 1 else 0).toByte()))

    // ------------------------------------------------------------ v1.4 : musique

    /** MEDIA : état (MEDIA_*), appli (20 octets), titre (48), artiste (40, jusqu'à la fin) ; rien d'autre si MEDIA_NONE. */
    fun encodeMedia(state: Int, app: String, title: String, artist: String): ByteArray =
        if (state == MEDIA_NONE) message(MSG_MEDIA, byteArrayOf(0))
        else message(MSG_MEDIA, byteArrayOf(state.toByte()) + field(app, 20) + field(title, 48) + nameBytes(artist, 40))

    /** Demande de la carte (Event) : MEDIA_PLAYPAUSE, MEDIA_NEXT ou MEDIA_PREV ; null si ce n'en est pas une. */
    fun parseMediaAction(v: ByteArray): Int? {
        if (v.size < 3 || (v[0].toInt() and 0xFF) != EVT_MEDIA_ACTION || v[1].toInt() < 1) return null
        return (v[2].toInt() and 0xFF).takeIf { it in 1..3 }
    }

    // ------------------------------------------------------------ v1.5 : météo

    /** Météo résumée pour la carte (voir WeatherCalc). */
    data class Weather(
        val tempC: Double,
        val code: Int,
        val windKmh: Double,
        val gustKmh: Double,
        val windFromDeg: Double,
        val rainProb: Int?, // % max sur 3 h, null inconnue
        val rainInH: Int?, // heures avant la pluie (0 : maintenant), null : pas de pluie dans les 6 h
    )

    /** WEATHER (11 octets) : lieu (WX_*), température (0,1 °C), code OMM, vent, rafales, direction, pluie (%), pluie dans (h). */
    fun encodeWeather(where: Int, w: Weather): ByteArray {
        fun u8(v: Double) = v.roundToLong().coerceIn(0, 254).toInt().toByte()
        val t = (w.tempC * 10).roundToLong().coerceIn(-32768, 32767).toInt()
        val dir = (((w.windFromDeg.roundToLong() % 360) + 360) % 360).toInt()
        return message(
            MSG_WEATHER,
            byteArrayOf(
                where.toByte(), (t and 0xFF).toByte(), ((t shr 8) and 0xFF).toByte(), w.code.coerceIn(0, 255).toByte(),
                u8(w.windKmh), u8(w.gustKmh), (dir and 0xFF).toByte(), (dir shr 8).toByte(),
                (w.rainProb?.coerceIn(0, 100) ?: 255).toByte(), (w.rainInH?.coerceIn(0, 254) ?: 255).toByte(), 0,
            ),
        )
    }

    /** Demande de la carte (Event) : météo au point (latitude, longitude) ; null si ce n'en est pas une. */
    fun parseWeatherReq(v: ByteArray): Pair<Double, Double>? {
        if (v.size < 10 || (v[0].toInt() and 0xFF) != EVT_WEATHER_REQ || (v[1].toInt() and 0xFF) < 8) return null
        val b = java.nio.ByteBuffer.wrap(v, 2, 8).order(java.nio.ByteOrder.LITTLE_ENDIAN)
        val lat = b.int / 1e7
        val lon = b.int / 1e7
        if (lat !in -90.0..90.0 || lon !in -180.0..180.0) return null
        return lat to lon
    }
}
