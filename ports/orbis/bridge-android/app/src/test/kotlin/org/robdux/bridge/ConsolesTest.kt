package org.robdux.bridge

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream

class ConsolesTest {
    @Test
    fun cleanStateHasNoSavedConsoles() {
        val empty = Consoles()
        assertTrue(empty.entries.isEmpty())
        assertNull(empty.selectedIp)
        assertNull(empty.selected)
    }

    @Test
    fun addSwitchEditRemoveAndPersistRoundTrip() {
        val livingRoom = Console("Vardagsrummet", "192.168.1.50")
        val bedroom = Console("Sovrummet", "192.168.1.51")

        var list = Consoles().save(livingRoom)
        assertEquals(livingRoom, list.selected)

        list = list.save(bedroom)
        assertEquals(2, list.entries.size)
        assertEquals(bedroom, list.selected)

        // Switch back to living room and persist
        list = Consoles(list.entries, livingRoom.ip)
        val out = ByteArrayOutputStream()
        list.writeTo(out)
        val restored = Consoles.readFrom(ByteArrayInputStream(out.toByteArray()))
        assertEquals(list, restored)
        assertEquals(livingRoom, restored.selected)

        // Edit selected console's name and IP
        val updatedLivingRoom = Console("TV-rummet", "192.168.1.60")
        list = restored.save(updatedLivingRoom, replacing = livingRoom)
        assertEquals(updatedLivingRoom, list.selected)
        assertEquals(2, list.entries.size)

        // Remove selected console -> falls back to remaining console
        list = list.remove(updatedLivingRoom)
        assertEquals(listOf(bedroom), list.entries)
        assertEquals(bedroom, list.selected)

        // Remove last console -> empty
        list = list.remove(bedroom)
        assertTrue(list.entries.isEmpty())
        assertNull(list.selected)
    }

    @Test(expected = IllegalArgumentException::class)
    fun rejectsDuplicateIp() {
        val a = Console("PS4 A", "192.168.1.50")
        val b = Console("PS4 B", "192.168.1.50")
        Consoles().save(a).save(b)
    }

    @Test
    fun privateAddressValidation() {
        assertNotNull(privateAddress("192.168.0.10"))
        assertNotNull(privateAddress("10.0.0.5"))
        assertNotNull(privateAddress("172.16.4.20"))

        assertNull(privateAddress(""))
        assertNull(privateAddress("8.8.8.8"))
        assertNull(privateAddress("127.0.0.1"))
        assertNull(privateAddress("ps4.local"))
        assertNull(privateAddress("192.168.01.10"))
        assertNull(privateAddress("192.168.1.10:9090"))
        assertNull(privateAddress("192.168.1.256"))
    }

    @Test
    fun sameLanChecksSubnetAndExcludesSelfAndBroadcast() {
        val phone = privateAddress("192.168.1.10")!!
        val ps4 = privateAddress("192.168.1.50")!!
        val otherLan = privateAddress("192.168.2.50")!!
        val broadcast = privateAddress("192.168.1.255")!!
        val network = privateAddress("192.168.1.0")!!

        assertTrue(sameLan(phone, 24, ps4))
        assertFalse(sameLan(phone, 24, phone))
        assertFalse(sameLan(phone, 24, otherLan))
        assertFalse(sameLan(phone, 24, broadcast))
        assertFalse(sameLan(phone, 24, network))
    }
}
