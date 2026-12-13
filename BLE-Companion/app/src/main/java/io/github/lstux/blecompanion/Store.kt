package io.github.lstux.blecompanion

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import io.github.lstux.blecompanion.proto.GeoParse
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/**
 * Ce que l'appli garde entre deux lancements :
 *  - les **lieux** (nom + position), envoyés à chaque carte connectée, qui les propose dans sa liste « Destination » ;
 *  - les **traces GPX** importées, envoyées à la demande sur la carte SD de la carte (dossier /routes/).
 */
object Store {
    const val MAX_PLACES = 16 // comme PLACES_MAX côté carte

    // ------------------------------------------------------------ lieux (SharedPreferences, en JSON)

    fun places(ctx: Context): List<GeoParse.Place> {
        val raw = ctx.getSharedPreferences("store", Context.MODE_PRIVATE).getString("places", "[]") ?: "[]"
        return try {
            val a = JSONArray(raw)
            (0 until a.length()).map {
                val o = a.getJSONObject(it)
                GeoParse.Place(o.getString("name"), o.getDouble("lat"), o.getDouble("lon"))
            }
        } catch (_: Exception) {
            emptyList()
        }
    }

    private fun savePlaces(ctx: Context, list: List<GeoParse.Place>) {
        val a = JSONArray()
        list.forEach { a.put(JSONObject().put("name", it.name).put("lat", it.lat).put("lon", it.lon)) }
        ctx.getSharedPreferences("store", Context.MODE_PRIVATE).edit().putString("places", a.toString()).apply()
    }

    /** Ajoute (ou remplace un lieu du même nom). false si la liste est pleine. */
    fun addPlace(ctx: Context, p: GeoParse.Place): Boolean {
        val l = places(ctx).filter { it.name != p.name }.toMutableList()
        if (l.size >= MAX_PLACES) return false
        l.add(p)
        savePlaces(ctx, l)
        return true
    }

    fun removePlace(ctx: Context, name: String) = savePlaces(ctx, places(ctx).filter { it.name != name })

    fun movePlace(ctx: Context, name: String, delta: Int) {
        val l = places(ctx).toMutableList()
        val i = l.indexOfFirst { it.name == name }
        val j = i + delta
        if (i < 0 || j < 0 || j >= l.size) return
        l.add(j, l.removeAt(i))
        savePlaces(ctx, l)
    }

    // ------------------------------------------------------------ traces GPX (fichiers de l'appli)

    private fun routesDir(ctx: Context) = File(ctx.filesDir, "routes").apply { mkdirs() }

    fun routes(ctx: Context): List<File> =
        routesDir(ctx).listFiles { f -> f.name.endsWith(".gpx", ignoreCase = true) }?.sortedBy { it.name.lowercase() }
            ?: emptyList()

    fun route(ctx: Context, name: String): File = File(routesDir(ctx), "$name.gpx")

    /** Nom sûr (celui que la carte utilisera aussi) : lettres, chiffres, - et _. */
    fun safeName(raw: String): String {
        val base = raw.substringAfterLast('/').removeSuffix(".gpx").removeSuffix(".GPX")
        val s = base.map { c -> if (c in 'a'..'z' || c in 'A'..'Z' || c in '0'..'9' || c == '-' || c == '_') c else '_' }
            .joinToString("").replace(Regex("_+"), "_").trim('_').take(32)
        return s.ifEmpty { "trace" }
    }

    /**
     * Importe un fichier GPX choisi ou partagé. Renvoie le nom retenu, ou un message d'erreur préfixé de « ! ».
     */
    fun importGpx(ctx: Context, uri: Uri): String {
        val display = ctx.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
            if (it.moveToFirst()) it.getString(0) else null
        } ?: uri.lastPathSegment ?: "trace"
        val bytes = try {
            ctx.contentResolver.openInputStream(uri)?.use { it.readBytes() }
        } catch (e: Exception) {
            null
        } ?: return "!fichier illisible"
        if (bytes.size > io.github.lstux.blecompanion.proto.BikeProto.FILE_MAX) return "!fichier trop gros (1 Mo maximum)"
        val head = String(bytes, 0, minOf(bytes.size, 4096), Charsets.UTF_8)
        if (!head.contains("<gpx", ignoreCase = true)) return "!ce n'est pas un fichier GPX"
        val name = safeName(gpxName(head) ?: display)
        route(ctx, name).writeBytes(bytes)
        return name
    }

    /** Nom de la trace dans le GPX (<name> de <trk> ou de <metadata>), s'il y en a un. */
    private fun gpxName(head: String): String? =
        Regex("<name>\\s*(?:<!\\[CDATA\\[)?([^<\\]]{1,60})").find(head)?.groupValues?.get(1)?.trim()?.takeIf { it.isNotEmpty() }

    fun removeRoute(ctx: Context, name: String) {
        route(ctx, name).delete()
    }

    /** Longueur approximative d'une trace (km), pour l'affichage. */
    fun routeKm(f: File): Double {
        val re = Regex("<(?:trkpt|rtept)[^>]*?lat=\"(-?[\\d.]+)\"[^>]*?lon=\"(-?[\\d.]+)\"|<(?:trkpt|rtept)[^>]*?lon=\"(-?[\\d.]+)\"[^>]*?lat=\"(-?[\\d.]+)\"")
        var km = 0.0
        var prev: Pair<Double, Double>? = null
        for (m in re.findAll(f.readText())) {
            val g = m.groupValues
            val p = if (g[1].isNotEmpty()) g[1].toDouble() to g[2].toDouble() else g[4].toDouble() to g[3].toDouble()
            prev?.let { km += haversineKm(it, p) }
            prev = p
        }
        return km
    }

    private fun haversineKm(a: Pair<Double, Double>, b: Pair<Double, Double>): Double {
        val r = 6371.0
        val dLat = Math.toRadians(b.first - a.first)
        val dLon = Math.toRadians(b.second - a.second)
        val h = Math.sin(dLat / 2).let { it * it } +
            Math.cos(Math.toRadians(a.first)) * Math.cos(Math.toRadians(b.first)) * Math.sin(dLon / 2).let { it * it }
        return 2 * r * Math.asin(Math.sqrt(h))
    }

    // ------------------------------------------------------------ téléphone : réglages et favoris

    const val MAX_CONTACTS = 8 // comme PHONE_CONTACTS côté carte

    data class Contact(val name: String, val number: String)

    private fun prefs(ctx: Context) = ctx.getSharedPreferences("store", Context.MODE_PRIVATE)

    /** Envoyer les notifications aux cartes. */
    fun notifEnabled(ctx: Context) = prefs(ctx).getBoolean("notif", true)
    fun setNotifEnabled(ctx: Context, on: Boolean) = prefs(ctx).edit().putBoolean("notif", on).apply()

    /** Météo (Open-Meteo) vers les cartes. */
    fun weatherEnabled(ctx: Context) = prefs(ctx).getBoolean("weather", true)
    fun setWeatherEnabled(ctx: Context, on: Boolean) = prefs(ctx).edit().putBoolean("weather", on).apply()

    /** Guidage de Google Maps vers les cartes. */
    fun navEnabled(ctx: Context) = prefs(ctx).getBoolean("nav", true)
    fun setNavEnabled(ctx: Context, on: Boolean) = prefs(ctx).edit().putBoolean("nav", on).apply()

    /** Toutes les applis (sinon : messages et appels manqués seulement). */
    fun notifAll(ctx: Context) = prefs(ctx).getBoolean("notifAll", false)
    fun setNotifAll(ctx: Context, on: Boolean) = prefs(ctx).edit().putBoolean("notifAll", on).apply()

    fun contacts(ctx: Context): List<Contact> = try {
        val a = JSONArray(prefs(ctx).getString("contacts", "[]"))
        (0 until a.length()).map { Contact(a.getJSONObject(it).getString("name"), a.getJSONObject(it).getString("number")) }
    } catch (_: Exception) {
        emptyList()
    }

    private fun saveContacts(ctx: Context, l: List<Contact>) {
        val a = JSONArray()
        l.forEach { a.put(JSONObject().put("name", it.name).put("number", it.number)) }
        prefs(ctx).edit().putString("contacts", a.toString()).apply()
    }

    fun addContact(ctx: Context, c: Contact): Boolean {
        val l = contacts(ctx).filter { it.number != c.number }.toMutableList()
        if (l.size >= MAX_CONTACTS) return false
        l.add(c)
        saveContacts(ctx, l)
        return true
    }

    fun removeContact(ctx: Context, number: String) = saveContacts(ctx, contacts(ctx).filter { it.number != number })

    fun moveContact(ctx: Context, number: String, delta: Int) {
        val l = contacts(ctx).toMutableList()
        val i = l.indexOfFirst { it.number == number }
        val j = i + delta
        if (i < 0 || j < 0 || j >= l.size) return
        l.add(j, l.removeAt(i))
        saveContacts(ctx, l)
    }
}
