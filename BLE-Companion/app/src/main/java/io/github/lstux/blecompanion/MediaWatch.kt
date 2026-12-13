package io.github.lstux.blecompanion

import android.content.ComponentName
import android.content.Context
import android.media.MediaMetadata
import android.media.session.MediaController
import android.media.session.MediaSessionManager
import android.media.session.PlaybackState
import android.os.Handler
import android.os.Looper
import io.github.lstux.blecompanion.proto.BikeProto

/**
 * Musique du téléphone pour les cartes : suit le lecteur actif (Spotify, YouTube Music, Deezer, podcasts…) grâce
 * aux « sessions média » d'Android, et le pilote (lecture/pause, suivant, précédent) à la demande de la carte.
 * Android n'ouvre ces sessions qu'aux applis qui ont l'accès aux notifications (celui de [NotifListener]).
 *
 * [onChange] reçoit l'état prêt à envoyer (MEDIA), seulement quand il change.
 */
class MediaWatch(private val ctx: Context, private val onChange: (ByteArray) -> Unit) {
    private val msm = ctx.getSystemService(MediaSessionManager::class.java)
    private val listenerName = ComponentName(ctx, NotifListener::class.java)
    private val main = Handler(Looper.getMainLooper())
    private var controller: MediaController? = null
    private var started = false
    private var last: ByteArray? = null

    /** Message MEDIA courant (pour une carte qui se connecte). */
    var current: ByteArray = BikeProto.encodeMedia(BikeProto.MEDIA_NONE, "", "", "")
        private set

    private val sessionsListener = MediaSessionManager.OnActiveSessionsChangedListener { list -> pick(list ?: emptyList()) }

    private val callback = object : MediaController.Callback() {
        override fun onPlaybackStateChanged(state: PlaybackState?) = publish()
        override fun onMetadataChanged(metadata: MediaMetadata?) = publish()
        override fun onSessionDestroyed() {
            pick(sessions())
        }
    }

    /** false si l'accès aux notifications n'est pas (encore) accordé ; on peut rappeler plus tard. */
    fun start(): Boolean {
        if (started) return true
        return try {
            msm?.addOnActiveSessionsChangedListener(sessionsListener, listenerName, main)
            started = true
            pick(sessions())
            true
        } catch (_: SecurityException) {
            false
        }
    }

    fun stop() {
        if (!started) return
        try {
            msm?.removeOnActiveSessionsChangedListener(sessionsListener)
        } catch (_: Exception) {
        }
        controller?.unregisterCallback(callback)
        controller = null
        started = false
    }

    private fun sessions(): List<MediaController> = try {
        msm?.getActiveSessions(listenerName) ?: emptyList()
    } catch (_: SecurityException) {
        emptyList()
    }

    private fun isPlaying(c: MediaController) = c.playbackState?.state == PlaybackState.STATE_PLAYING

    /** Le lecteur qui joue, sinon le plus récent (la liste d'Android est triée du plus récent au plus ancien). */
    private fun pick(list: List<MediaController>) {
        val c = list.firstOrNull { isPlaying(it) } ?: list.firstOrNull()
        if (c?.sessionToken != controller?.sessionToken) {
            controller?.unregisterCallback(callback)
            controller = c
            c?.registerCallback(callback, main)
        }
        publish()
    }

    private fun publish() {
        val c = controller
        val m = if (c == null) {
            BikeProto.encodeMedia(BikeProto.MEDIA_NONE, "", "", "")
        } else {
            val md = c.metadata
            val title = md?.getString(MediaMetadata.METADATA_KEY_TITLE) ?: md?.getString(MediaMetadata.METADATA_KEY_DISPLAY_TITLE) ?: ""
            val artist = md?.getString(MediaMetadata.METADATA_KEY_ARTIST) ?: md?.getString(MediaMetadata.METADATA_KEY_ALBUM_ARTIST)
                ?: md?.getString(MediaMetadata.METADATA_KEY_DISPLAY_SUBTITLE) ?: ""
            val app = try {
                ctx.packageManager.getApplicationLabel(ctx.packageManager.getApplicationInfo(c.packageName, 0)).toString()
            } catch (_: Exception) {
                c.packageName.substringAfterLast('.')
            }
            val st = if (isPlaying(c)) BikeProto.MEDIA_PLAYING else BikeProto.MEDIA_PAUSED
            BikeProto.encodeMedia(st, app, title, artist)
        }
        current = m
        if (last?.contentEquals(m) == true) return
        last = m
        onChange(m)
    }

    /** Action demandée depuis la carte ; renvoie un court texte d'état. */
    fun act(action: Int): String {
        val c = controller ?: sessions().firstOrNull()?.also { pick(listOf(it)) } ?: return "musique : aucun lecteur"
        val t = c.transportControls
        return when (action) {
            BikeProto.MEDIA_PLAYPAUSE -> if (isPlaying(c)) { t.pause(); "musique en pause" } else { t.play(); "lecture" }
            BikeProto.MEDIA_NEXT -> { t.skipToNext(); "morceau suivant" }
            BikeProto.MEDIA_PREV -> { t.skipToPrevious(); "morceau précédent" }
            else -> "action musique inconnue"
        }
    }
}
