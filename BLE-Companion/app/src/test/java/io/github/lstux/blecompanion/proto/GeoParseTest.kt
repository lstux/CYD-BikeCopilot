package io.github.lstux.blecompanion.proto

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

class GeoParseTest {
    private fun near(exp: Pair<Double, Double>, got: Pair<Double, Double>?) {
        assertNotNull(got)
        assertEquals(exp.first, got!!.first, 1e-6)
        assertEquals(exp.second, got.second, 1e-6)
    }

    @Test
    fun lienGoogleAvecLieuExact() {
        // Adresse finale d'un lien maps.app.goo.gl : le lieu (!3d!4d) prime sur le centre de la carte (@)
        val u = "https://www.google.com/maps/place/Tour+Eiffel/@48.8583701,2.2919064,17z/data=!3m1!4b1!4m6!3m5!1s0x47e66e2964e34e2d:0x8ddca9ee380ef7e0!8m2!3d48.8583701!4d2.2944813!16zL20vMDJqODE"
        near(48.8583701 to 2.2944813, GeoParse.coordsInUrl(u))
        assertEquals("Tour Eiffel", GeoParse.nameFromShare(u))
    }

    @Test
    fun pageDeConsentementGoogle() {
        // En Europe, le lien court passe par consent.google.com : la vraie adresse est encodée dans « continue »
        val u = "https://consent.google.com/m?continue=https://www.google.com/maps/place/Gare%2Bd%2527Angers/@47.4646,-0.5563,17z/data%3D!3d47.4648!4d-0.5566&gl=FR"
        near(47.4648 to -0.5566, GeoParse.coordsInUrl(u))
    }

    @Test
    fun autresCartes() {
        near(47.47 to -0.55, GeoParse.coordsInUrl("https://www.openstreetmap.org/?mlat=47.47&mlon=-0.55#map=15/47.47/-0.55"))
        near(45.1 to 5.7, GeoParse.coordsInUrl("https://www.openstreetmap.org/#map=12/45.1/5.7"))
        near(48.85 to 2.35, GeoParse.coordsInUrl("https://maps.apple.com/?ll=48.85,2.35&q=Paris"))
        near(43.3 to 5.4, GeoParse.coordsInUrl("https://www.google.com/maps/dir/?api=1&destination=43.3,+5.4"))
        assertNull(GeoParse.coordsInUrl("https://maps.app.goo.gl/AbCdEf123"))
    }

    @Test
    fun geoUri() {
        val p = GeoParse.fromGeoUri("geo:48.85,2.29?q=48.8584,2.2945(Tour%20Eiffel)")
        assertNotNull(p)
        assertEquals("Tour Eiffel", p!!.name)
        assertEquals(48.8584, p.lat, 1e-9)
        val q = GeoParse.fromGeoUri("geo:47.1,-1.5")
        assertEquals(-1.5, q!!.lon, 1e-9)
        assertNull(GeoParse.fromGeoUri("geo:0,0?q=10+rue+de+la+Paix+Paris"))
        assertEquals("10 rue de la Paix Paris", GeoParse.geoUriQuery("geo:0,0?q=10%20rue%20de%20la%20Paix%20Paris"))
    }

    @Test
    fun texteGoogleMaps() {
        val t = "Boulangerie du Château\n12 Rue du Château, 49000 Angers\nhttps://maps.app.goo.gl/XyZ123"
        assertEquals(listOf("https://maps.app.goo.gl/XyZ123"), GeoParse.urls(t))
        assertEquals("Boulangerie du Château", GeoParse.nameFromShare(t))
        assertNull(GeoParse.coordsInText(t)) // « 12 » et « 49000 » ne sont pas des coordonnées
        assertEquals(2, GeoParse.addressLines(t).size)
    }

    @Test
    fun coordonneesDansLeTexte() {
        near(48.8584 to 2.2945, GeoParse.coordsInText("RDV ici : 48.8584, 2.2945 !"))
        near(-33.9 to 151.2, GeoParse.coordsInText("-33.9;151.2"))
        assertNull(GeoParse.coordsInText("95.1, 2.3")) // latitude impossible
    }
}
