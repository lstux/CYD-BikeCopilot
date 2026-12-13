package io.github.lstux.blecompanion

import android.app.Notification
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import android.provider.Telephony
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import io.github.lstux.blecompanion.proto.BikeProto

/**
 * Lit les notifications du téléphone (il faut l'autoriser : Réglages Android → Accès aux notifications,
 * bouton dans l'écran « Téléphone » de l'appli) et les transmet au pont, qui les envoie aux cartes (NOTIFY).
 *
 * Par défaut : messages (SMS, WhatsApp, Signal…) et appels manqués. Option « toutes les applis » dans l'écran Téléphone.
 * La notification d'appel (sonnerie) n'est pas transmise telle quelle : on n'en garde que le nom de l'appelant,
 * l'état de l'appel venant de la téléphonie (BridgeService).
 */
class NotifListener : NotificationListenerService() {
    private val recent = HashMap<String, Long>() // clé + texte -> heure d'envoi (les applis republient souvent)

    override fun onNotificationPosted(sbn: StatusBarNotification) {
        if (sbn.packageName == packageName) return
        val n = sbn.notification ?: return
        val x = n.extras ?: return
        val category = n.category ?: ""

        // Appel en cours / entrant : seulement le nom
        if (category == Notification.CATEGORY_CALL) {
            val name = (x.getCharSequence(Notification.EXTRA_TITLE) ?: "").toString().trim()
            if (name.isNotEmpty() && name != Bridge.callerName) {
                Bridge.callerName = name
                Bridge.commands.tryEmit(Command.CallerName(name))
            }
            return
        }
        if (!Store.notifEnabled(this)) return
        if (n.flags and Notification.FLAG_GROUP_SUMMARY != 0) return // résumé d'un groupe : les messages arrivent à part
        if (n.flags and Notification.FLAG_ONGOING_EVENT != 0) return // musique, navigation, téléchargements…

        val kind = when {
            category == "missed_call" -> BikeProto.NOTIF_MISSED_CALL // Notification.CATEGORY_MISSED_CALL (Android 11)
            category == Notification.CATEGORY_MESSAGE || x.containsKey(Notification.EXTRA_MESSAGES) ||
                sbn.packageName == Telephony.Sms.getDefaultSmsPackage(this) -> BikeProto.NOTIF_MESSAGE
            else -> BikeProto.NOTIF_OTHER
        }
        if (kind == BikeProto.NOTIF_OTHER && !Store.notifAll(this)) return

        val title = (x.getCharSequence(Notification.EXTRA_CONVERSATION_TITLE) ?: x.getCharSequence(Notification.EXTRA_TITLE) ?: "")
            .toString().trim()
        val text = lastMessage(x) ?: (x.getCharSequence(Notification.EXTRA_BIG_TEXT) ?: x.getCharSequence(Notification.EXTRA_TEXT) ?: "")
            .toString().trim()
        if (title.isEmpty() && text.isEmpty()) return

        // même notification republiée à l'identique (mise à jour, regroupement) : ignorée pendant 30 s
        val now = SystemClock.elapsedRealtime()
        val dedup = sbn.key + "|" + text
        val last = recent[dedup]
        if (last != null && now - last < 30_000) return
        recent[dedup] = now
        if (recent.size > 50) recent.entries.removeAll { now - it.value > 60_000 }

        val app = try {
            packageManager.getApplicationLabel(packageManager.getApplicationInfo(sbn.packageName, 0)).toString()
        } catch (_: Exception) {
            sbn.packageName.substringAfterLast('.')
        }
        Bridge.commands.tryEmit(Command.Notify(sbn.key.hashCode() and 0xFFFF, kind, app, title, text))
    }

    /** Dernier message d'une conversation (style « messagerie ») : « Expéditeur : texte » si c'est un groupe. */
    private fun lastMessage(x: Bundle): String? {
        val msgs = if (Build.VERSION.SDK_INT >= 33) {
            x.getParcelableArray(Notification.EXTRA_MESSAGES, android.os.Parcelable::class.java)
        } else {
            @Suppress("DEPRECATION")
            x.getParcelableArray(Notification.EXTRA_MESSAGES)
        } ?: return null
        val b = msgs.lastOrNull() as? Bundle ?: return null
        val text = b.getCharSequence("text")?.toString()?.trim() ?: return null
        val group = x.getBoolean(Notification.EXTRA_IS_GROUP_CONVERSATION, false)
        val sender = b.getCharSequence("sender")?.toString()
        return if (group && !sender.isNullOrEmpty()) "$sender : $text" else text
    }
}
