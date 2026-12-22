package org.chiakey.android

import org.chiakey.android.core.LexiconManifestVerifier
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.security.KeyPairGenerator
import java.security.Signature
import java.security.interfaces.ECPublicKey
import java.security.spec.ECGenParameterSpec
import java.util.Base64

class LexiconManifestVerifierTest {
    private val sampleHash = "a".repeat(64)

    private fun validFormat3Manifest(
        version: String = "2026.12.7",
        keyId: String = "2026a"
    ): String = """
        {
          "format": 3,
          "version": "$version",
          "published_at": "2026-12-07T00:00:00Z",
          "key_id": "$keyId",
          "files": [
            {"role": "lexicon-db", "name": "lexicon.db", "size": 100, "sha256": "$sampleHash"},
            {"role": "bigram-store", "name": "bigrams.ckb", "size": 200, "sha256": "$sampleHash"},
            {"role": "char-pair-store", "name": "chars.ckc", "size": 300, "sha256": "$sampleHash"},
            {"role": "trigram-store", "name": "trigrams.ckt", "size": 400, "sha256": "$sampleHash"}
          ],
          "probes": [
            {"layout": "Standard", "keys": "su3cl3", "expect": "你好"}
          ]
        }
    """.trimIndent()

    @Test
    fun builtInPublicKeyHexParsesAsValidP256Key() {
        val key = LexiconManifestVerifier.publicKeyFromPointHex(
            LexiconManifestVerifier.TRUSTED_KEY_POINT_HEX
        )
        assertEquals("EC", key.algorithm)
        assertTrue(key is ECPublicKey)
    }

    @Test
    fun verifiesValidAndRejectsTamperedEcdsaSignature() {
        val kpg = KeyPairGenerator.getInstance("EC")
        kpg.initialize(ECGenParameterSpec("secp256r1"))
        val pair = kpg.generateKeyPair()
        val pub = pair.public as ECPublicKey
        val x = pub.w.affineX.toByteArray().let { padTo32(it) }
        val y = pub.w.affineY.toByteArray().let { padTo32(it) }
        val pointHex = "04" + LexiconManifestVerifier.toHex(x) + LexiconManifestVerifier.toHex(y)

        val manifestBytes = validFormat3Manifest().toByteArray(Charsets.UTF_8)
        val signer = Signature.getInstance("SHA256withECDSA")
        signer.initSign(pair.private)
        signer.update(manifestBytes)
        val sigBase64 = Base64.getEncoder().encodeToString(signer.sign())

        assertTrue(LexiconManifestVerifier.verifySignature(manifestBytes, sigBase64, pointHex))

        val tampered = manifestBytes.copyOf()
        tampered[tampered.lastIndex] = (tampered[tampered.lastIndex].toInt() xor 1).toByte()
        assertFalse(LexiconManifestVerifier.verifySignature(tampered, sigBase64, pointHex))
        assertFalse(
            LexiconManifestVerifier.verifySignature(
                manifestBytes,
                sigBase64,
                LexiconManifestVerifier.TRUSTED_KEY_POINT_HEX
            )
        )
    }

    @Test
    fun parsesValidFormat3Manifest() {
        val manifest = LexiconManifestVerifier.parseAndValidateManifest(
            validFormat3Manifest().toByteArray(Charsets.UTF_8)
        )
        assertEquals(3, manifest.format)
        assertEquals("2026.12.7", manifest.version)
        assertEquals("2026a", manifest.keyId)
        assertEquals(4, manifest.files.size)
    }

    @Test(expected = IllegalArgumentException::class)
    fun rejectsDevVersion() {
        LexiconManifestVerifier.parseAndValidateManifest(
            validFormat3Manifest(version = "dev").toByteArray(Charsets.UTF_8)
        )
    }

    @Test(expected = IllegalArgumentException::class)
    fun rejectsUnexpectedKeyId() {
        LexiconManifestVerifier.parseAndValidateManifest(
            validFormat3Manifest(keyId = "unknown").toByteArray(Charsets.UTF_8)
        )
    }

    @Test(expected = IllegalArgumentException::class)
    fun rejectsUnsafeFilename() {
        val bad = validFormat3Manifest().replace("lexicon.db", "../evil.db")
        LexiconManifestVerifier.parseAndValidateManifest(bad.toByteArray(Charsets.UTF_8))
    }

    private fun padTo32(bytes: ByteArray): ByteArray {
        return when {
            bytes.size == 32 -> bytes
            bytes.size > 32 -> bytes.copyOfRange(bytes.size - 32, bytes.size)
            else -> ByteArray(32 - bytes.size) + bytes
        }
    }
}
