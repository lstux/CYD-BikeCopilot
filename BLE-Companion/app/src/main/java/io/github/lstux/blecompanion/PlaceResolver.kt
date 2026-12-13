package io.github.lstux.blecompanion

import android.content.Context
import android.location.Address
import android.location.Geocoder
import android.os.Build
import io.github.lstux.blecompanion.proto.GeoParse
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import java.net.HttpURLConnection
import java.net.URL
import java.util.Locale
import kotlin.coroutines.resume

/**
 * Transforme ce qu'une autre appli partage en lieu (nom + position) :
 *  1. coordonnées dans une adresse `geo:`, dans le texte ou dans un lien ;
 *  2. sinon, suit les redirections des liens courts (maps.app.goo.gl…) et cherche dans chaque adresse obtenue ;
 *  3. sinon, cherche l'adresse écrite avec le géocodeur d'Android (réseau nécessaire).
 * À appeler hors du fil de l'écran (fonction suspendue, réseau).
 */
object PlaceResolver {
    class Result(val place: GeoParse.Place?, val error: String = "")

    suspend fun resolve(ctx: Context, text: String): Result = withContext(Dispatchers.IO) {
        val t = text.trim()
        GeoParse.fromGeoUri(t)?.let { return@withContext Result(it.copy(name = it.name.ifEmpty { "Lieu partagé" })) }
        GeoParse.geoUriQuery(t)?.let { q ->
            return@withContext geocode(ctx, listOf(q), q)
        }
        val urls = GeoParse.urls(t)
        var name = GeoParse.nameFromShare(t, urls)
        GeoParse.coordsInText(t)?.let { return@withContext Result(GeoParse.Place(name.ifEmpty { "Lieu partagé" }, it.first, it.second)) }
        for (u in urls) {
            GeoParse.coordsInUrl(u)?.let { return@withContext Result(GeoParse.Place(name.ifEmpty { "Lieu partagé" }, it.first, it.second)) }
            for (hop in followRedirects(u)) {
                if (name.isEmpty()) name = GeoParse.nameFromShare(hop, listOf(hop))
                GeoParse.coordsInUrl(hop)?.let { return@withContext Result(GeoParse.Place(name.ifEmpty { "Lieu partagé" }, it.first, it.second)) }
            }
        }
        val lines = GeoParse.addressLines(t)
        if (lines.isEmpty()) return@withContext Result(null, "aucune position trouvée dans ce partage")
        // « Nom » puis « adresse » : on essaie l'adresse d'abord, puis le tout
        geocode(ctx, lines.drop(1).ifEmpty { lines } + listOf(lines.joinToString(", ")), name)
    }

    /** Adresses successives d'un lien (redirections HTTP suivies à la main, 6 au plus). */
    private fun followRedirects(start: String): List<String> {
        val out = mutableListOf<String>()
        var url = start
        repeat(6) {
            val c = try {
                (URL(url).openConnection() as HttpURLConnection).apply {
                    instanceFollowRedirects = false
                    connectTimeout = 6000
                    readTimeout = 6000
                    setRequestProperty("User-Agent", "Mozilla/5.0 (Android) BLE-Companion")
                }
            } catch (_: Exception) {
                return out
            }
            try {
                val code = c.responseCode
                val loc = c.getHeaderField("Location")
                if (code !in 300..399 || loc.isNullOrEmpty()) return out
                url = URL(URL(url), loc).toString()
                out.add(url)
            } catch (_: Exception) {
                return out
            } finally {
                c.disconnect()
            }
        }
        return out
    }

    private suspend fun geocode(ctx: Context, queries: List<String>, name: String): Result {
        if (!Geocoder.isPresent()) return Result(null, "pas de position dans ce partage, et pas de géocodeur sur ce téléphone")
        val g = Geocoder(ctx, Locale.getDefault())
        for (q in queries) {
            val a = try {
                if (Build.VERSION.SDK_INT >= 33) {
                    withTimeoutOrNull(8000) {
                        suspendCancellableCoroutine { k ->
                            g.getFromLocationName(q, 1, object : Geocoder.GeocodeListener {
                                override fun onGeocode(addresses: MutableList<Address>) {
                                    if (k.isActive) k.resume(addresses.firstOrNull())
                                }

                                override fun onError(errorMessage: String?) {
                                    if (k.isActive) k.resume(null)
                                }
                            })
                        }
                    }
                } else {
                    @Suppress("DEPRECATION")
                    g.getFromLocationName(q, 1)?.firstOrNull()
                }
            } catch (_: Exception) {
                null
            }
            if (a != null) return Result(GeoParse.Place(name.ifEmpty { q }.take(60), a.latitude, a.longitude))
        }
        return Result(null, "adresse introuvable (réseau ?)")
    }
}
