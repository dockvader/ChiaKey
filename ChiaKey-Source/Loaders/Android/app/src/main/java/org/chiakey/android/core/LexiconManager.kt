package org.chiakey.android.core

import android.content.Context
import android.net.Uri
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URL
import java.security.KeyFactory
import java.security.MessageDigest
import java.security.PublicKey
import java.security.Signature
import java.security.spec.X509EncodedKeySpec
import java.util.Base64
import java.util.Locale

data class LexiconFileEntry(
    val role: String,
    val name: String,
    val size: Long,
    val sha256: String
)

data class LexiconManifest(
    val format: Int,
    val version: String,
    val keyId: String,
    val files: List<LexiconFileEntry>
)

data class LexiconStatus(
    val installed: Boolean,
    val version: String,
    val packageName: String,
    val format: Int,
    val databasePath: String,
    val packageRoot: String
)

/**
 * Pure JVM-testable manifest parsing and ECDSA P-256 verification matching
 * Docs/LexiconV2Contract.md and ChiaKeyCore's built-in trust store.
 */
object LexiconManifestVerifier {
    const val MAX_MANIFEST_BYTES = 64 * 1024
    const val MAX_SIGNATURE_BYTES = 1024

    // Pinned public key "2026a" from LexiconPackageSignature.cpp
    const val TRUSTED_KEY_ID = "2026a"
    const val TRUSTED_KEY_POINT_HEX =
        "0425979430ad55208a9c97b5a53fcc51582bec4de5469a3332d5f0a73e0284eb58" +
            "2f6579b862b22849a7e3271a5f89bfc883cac1f330b882664339aada7d954e02"

    // ASN.1 SubjectPublicKeyInfo prefix for uncompressed secp256r1 (P-256) point
    private val P256_SPKI_PREFIX = byteArrayOf(
        0x30, 0x59, 0x30, 0x13, 0x06, 0x07, 0x2A, 0x86.toByte(),
        0x48, 0xCE.toByte(), 0x3D, 0x02, 0x01, 0x06, 0x08, 0x2A,
        0x86.toByte(), 0x48, 0xCE.toByte(), 0x3D, 0x03, 0x01, 0x07, 0x03,
        0x42, 0x00
    )

    private val SAFE_NAME_REGEX = Regex("^[A-Za-z0-9][A-Za-z0-9._-]*$")
    private val SHA256_REGEX = Regex("^[0-9a-f]{64}$")

    private val EXPECTED_FILENAMES = mapOf(
        "bigram-store" to "bigrams.ckb",
        "char-pair-store" to "chars.ckc",
        "trigram-store" to "trigrams.ckt"
    )

    fun decodeHex(hex: String): ByteArray {
        require(hex.length % 2 == 0) { "Odd hex length" }
        return ByteArray(hex.length / 2) { i ->
            hex.substring(i * 2, i * 2 + 2).toInt(16).toByte()
        }
    }

    fun toHex(bytes: ByteArray): String {
        val digits = "0123456789abcdef"
        val chars = CharArray(bytes.size * 2)
        for (i in bytes.indices) {
            val v = bytes[i].toInt() and 0xFF
            chars[i * 2] = digits[v ushr 4]
            chars[i * 2 + 1] = digits[v and 0x0F]
        }
        return String(chars)
    }

    fun sha256Hex(bytes: ByteArray): String {
        val digest = MessageDigest.getInstance("SHA-256").digest(bytes)
        return toHex(digest)
    }

    fun publicKeyFromPointHex(pointHex: String): PublicKey {
        val point = decodeHex(pointHex)
        require(point.size == 65 && point[0] == 0x04.toByte()) {
            "Invalid uncompressed P-256 public key point"
        }
        val spki = P256_SPKI_PREFIX + point
        return KeyFactory.getInstance("EC").generatePublic(X509EncodedKeySpec(spki))
    }

    fun verifySignature(
        manifestBytes: ByteArray,
        signatureBase64: String,
        trustedKeyPointHex: String = TRUSTED_KEY_POINT_HEX
    ): Boolean {
        if (manifestBytes.isEmpty() || manifestBytes.size > MAX_MANIFEST_BYTES) return false
        val trimmed = signatureBase64.trim()
        if (trimmed.isEmpty() || trimmed.length > MAX_SIGNATURE_BYTES) return false
        return try {
            val der = Base64.getDecoder().decode(trimmed)
            val key = publicKeyFromPointHex(trustedKeyPointHex)
            val verifier = Signature.getInstance("SHA256withECDSA")
            verifier.initVerify(key)
            verifier.update(manifestBytes)
            verifier.verify(der)
        } catch (_: Exception) {
            false
        }
    }

    fun parseAndValidateManifest(
        manifestBytes: ByteArray,
        expectedKeyId: String = TRUSTED_KEY_ID,
        supportedFormats: Set<Int> = setOf(2, 3)
    ): LexiconManifest {
        require(manifestBytes.isNotEmpty() && manifestBytes.size <= MAX_MANIFEST_BYTES) {
            "Manifest size out of bounds"
        }
        val json = JSONObject(String(manifestBytes, Charsets.UTF_8))
        val format = json.getInt("format")
        require(format in supportedFormats) { "Unsupported lexicon format: $format" }

        val version = json.getString("version")
        require(version.isNotBlank() && version != "dev") { "Invalid lexicon version: $version" }

        val keyId = json.getString("key_id")
        require(keyId == expectedKeyId) { "Unexpected signing key_id: $keyId" }

        val filesArr = json.getJSONArray("files")
        val files = mutableListOf<LexiconFileEntry>()
        val seenRoles = mutableSetOf<String>()
        val seenNames = mutableSetOf<String>()

        for (i in 0 until filesArr.length()) {
            val obj = filesArr.getJSONObject(i)
            val role = obj.getString("role")
            val name = obj.getString("name")
            val size = obj.getLong("size")
            val sha256 = obj.getString("sha256")

            require(seenRoles.add(role)) { "Duplicate role: $role" }
            require(
                name.matches(SAFE_NAME_REGEX) &&
                    !name.endsWith('.') &&
                    name != "manifest.json" &&
                    name != "manifest.json.sig" &&
                    name != "in-use.lock"
            ) { "Unsafe filename: $name" }
            require(seenNames.add(name.lowercase(Locale.US))) { "Duplicate filename: $name" }
            EXPECTED_FILENAMES[role]?.let { expected ->
                require(name == expected) { "Role $role must use filename $expected, got $name" }
            }
            require(size > 0) { "Invalid size for $name" }
            require(sha256.matches(SHA256_REGEX)) { "Invalid sha256 for $name" }

            files += LexiconFileEntry(role, name, size, sha256)
        }

        val requiredRoles = if (format == 3) {
            setOf("lexicon-db", "bigram-store", "char-pair-store", "trigram-store")
        } else {
            setOf("lexicon-db", "bigram-store")
        }
        require(seenRoles == requiredRoles) {
            "Format $format requires roles $requiredRoles, got $seenRoles"
        }

        return LexiconManifest(format, version, keyId, files)
    }
}

/**
 * Manages ChiaKey V2 lexicon packages on Android storage.
 * Follows the directory layout in Docs/LexiconV2Contract.md:
 *   <filesDir>/LexiconV2/f<F>/packages/<version>-<hash12>/
 *   <filesDir>/LexiconV2/f<F>/current.json
 */
class LexiconManager(private val context: Context) {
    val lexiconRoot: File = File(context.filesDir, "LexiconV2")
    val writableDir: File = File(context.filesDir, "UserData").apply { mkdirs() }
    val resourceDir: File = File(context.filesDir, "Resources").apply { mkdirs() }

    private fun cdnManifestUrl(format: Int) =
        "https://cdn.chiaki.ch/chiakey/lexicon-v2/f$format/manifest.json"

    private fun cdnSignatureUrl(format: Int) =
        "https://cdn.chiaki.ch/chiakey/lexicon-v2/f$format/manifest.json.sig"

    private fun cdnFileUrl(format: Int, version: String, name: String) =
        "https://cdn.chiaki.ch/chiakey/lexicon-v2/f$format/$version/$name"

    private fun githubManifestUrl(format: Int) =
        "https://github.com/chiakich/ChiaKey-Lexicon-V2/releases/latest/download/manifest-f$format.json"

    private fun githubSignatureUrl(format: Int) =
        "https://github.com/chiakich/ChiaKey-Lexicon-V2/releases/latest/download/manifest-f$format.json.sig"

    private fun githubFileUrl(version: String, name: String) =
        "https://github.com/chiakich/ChiaKey-Lexicon-V2/releases/download/$version/$name"

    fun status(): LexiconStatus {
        for (format in listOf(3, 2)) {
            val fmtDir = File(lexiconRoot, "f$format")
            val currentFile = File(fmtDir, "current.json")
            if (currentFile.isFile) {
                try {
                    val json = JSONObject(currentFile.readText(Charsets.UTF_8))
                    val pkgName = json.getString("package")
                    val pkgDir = File(File(fmtDir, "packages"), pkgName)
                    val db = File(pkgDir, "lexicon.db")
                    val bigrams = File(pkgDir, "bigrams.ckb")
                    if (db.isFile && bigrams.isFile) {
                        val version = pkgName.substringBeforeLast('-', missingDelimiterValue = pkgName)
                        return LexiconStatus(
                            installed = true,
                            version = version,
                            packageName = pkgName,
                            format = format,
                            databasePath = db.absolutePath,
                            packageRoot = lexiconRoot.absolutePath
                        )
                    }
                } catch (_: Exception) {
                    // Fall through to lower format or missing
                }
            }
        }
        // Fallback: direct bundled or imported directory
        val fallbackDir = File(context.filesDir, "LexiconFallback")
        val fallbackDb = File(fallbackDir, "lexicon.db")
        val fallbackBigrams = File(fallbackDir, "bigrams.ckb")
        if (fallbackDb.isFile && fallbackBigrams.isFile) {
            return LexiconStatus(
                installed = true,
                version = "imported",
                packageName = "fallback",
                format = 0,
                databasePath = fallbackDb.absolutePath,
                packageRoot = ""
            )
        }
        return LexiconStatus(
            installed = false,
            version = "",
            packageName = "",
            format = 0,
            databasePath = "",
            packageRoot = lexiconRoot.absolutePath
        )
    }

    /**
     * Downloads and verifies the latest signed ChiaKey V2 lexicon package (format 3, falling back
     * to format 2 if unavailable).
     */
    suspend fun downloadLatestPackage(
        onProgress: (String, Int) -> Unit
    ): Result<LexiconStatus> = withContext(Dispatchers.IO) {
        try {
            val format = 3
            onProgress("檢查詞庫更新…", 5)

            var usedCdn = true
            var manifestBytes: ByteArray? = null
            var signatureText: String? = null

            try {
                manifestBytes = httpGetBytes(cdnManifestUrl(format), LexiconManifestVerifier.MAX_MANIFEST_BYTES)
                signatureText = httpGetBytes(cdnSignatureUrl(format), LexiconManifestVerifier.MAX_SIGNATURE_BYTES)
                    .toString(Charsets.UTF_8)
                if (!LexiconManifestVerifier.verifySignature(manifestBytes, signatureText)) {
                    manifestBytes = null
                    signatureText = null
                }
            } catch (_: Exception) {
                manifestBytes = null
                signatureText = null
            }

            if (manifestBytes == null || signatureText == null) {
                usedCdn = false
                onProgress("改由 GitHub 下載 manifest…", 10)
                manifestBytes = httpGetBytes(
                    githubManifestUrl(format),
                    LexiconManifestVerifier.MAX_MANIFEST_BYTES
                )
                signatureText = httpGetBytes(
                    githubSignatureUrl(format),
                    LexiconManifestVerifier.MAX_SIGNATURE_BYTES
                ).toString(Charsets.UTF_8)
                if (!LexiconManifestVerifier.verifySignature(manifestBytes, signatureText)) {
                    return@withContext Result.failure(SecurityException("詞庫 manifest 簽章驗證失敗"))
                }
            }

            val manifest = LexiconManifestVerifier.parseAndValidateManifest(manifestBytes)
            val manifestHash12 = LexiconManifestVerifier.sha256Hex(manifestBytes).take(12)
            val pkgName = "${manifest.version}-$manifestHash12"
            val fmtDir = File(lexiconRoot, "f${manifest.format}")
            val packagesDir = File(fmtDir, "packages").apply { mkdirs() }
            val stagingDir = File(fmtDir, "staging-${System.currentTimeMillis()}").apply { mkdirs() }

            try {
                File(stagingDir, "manifest.json").writeBytes(manifestBytes)
                File(stagingDir, "manifest.json.sig").writeText(signatureText, Charsets.UTF_8)

                val totalBytes = manifest.files.sumOf { it.size }.coerceAtLeast(1L)
                var doneBytes = 0L

                for (entry in manifest.files) {
                    val target = File(stagingDir, entry.name)
                    val primary = if (usedCdn) {
                        cdnFileUrl(manifest.format, manifest.version, entry.name)
                    } else {
                        githubFileUrl(manifest.version, entry.name)
                    }
                    val secondary = githubFileUrl(manifest.version, entry.name)

                    val downloadedHash = try {
                        downloadFileVerified(primary, target, entry.size) { fileDone ->
                            val pct = 15 + ((doneBytes + fileDone) * 80 / totalBytes).toInt()
                            onProgress("下載 ${entry.name}…", pct.coerceIn(15, 95))
                        }
                    } catch (e: Exception) {
                        if (primary == secondary) throw e
                        downloadFileVerified(secondary, target, entry.size) { fileDone ->
                            val pct = 15 + ((doneBytes + fileDone) * 80 / totalBytes).toInt()
                            onProgress("改由 GitHub 下載 ${entry.name}…", pct.coerceIn(15, 95))
                        }
                    }

                    if (downloadedHash != entry.sha256) {
                        throw SecurityException("${entry.name} SHA-256 驗證失敗")
                    }
                    target.setReadOnly()
                    doneBytes += entry.size
                }

                // Create lock file expected by ChiaKeyCore ActivePackage
                File(stagingDir, "in-use.lock").createNewFile()

                onProgress("啟用詞庫 ${manifest.version}…", 97)
                val destDir = File(packagesDir, pkgName)
                if (destDir.exists()) destDir.deleteRecursively()
                if (!stagingDir.renameTo(destDir)) {
                    stagingDir.copyRecursively(destDir, overwrite = true)
                    stagingDir.deleteRecursively()
                }

                // Atomic write of current.json
                val currentTmp = File(fmtDir, "current.json.tmp")
                val currentJson = JSONObject()
                    .put("schema", 1)
                    .put("package", pkgName)
                currentTmp.writeText(currentJson.toString() + "\n", Charsets.UTF_8)
                val currentFile = File(fmtDir, "current.json")
                if (!currentTmp.renameTo(currentFile)) {
                    currentFile.writeText(currentJson.toString() + "\n", Charsets.UTF_8)
                    currentTmp.delete()
                }

                // Clean up older packages if unused
                packagesDir.listFiles()?.forEach { child ->
                    if (child.isDirectory && child.name != pkgName) {
                        child.deleteRecursively()
                    }
                }

                onProgress("完成！", 100)
                Result.success(status())
            } finally {
                if (stagingDir.exists()) stagingDir.deleteRecursively()
            }
        } catch (e: Exception) {
            Result.failure(e)
        }
    }

    /**
     * Imports local ChiaKey V2 lexicon files selected via Android Storage Access Framework.
     * Requires at least lexicon.db and bigrams.ckb; accepts optional chars.ckc and trigrams.ckt.
     */
    suspend fun importLocalFiles(
        uris: List<Uri>,
        resolveDisplayName: (Uri) -> String?
    ): Result<LexiconStatus> = withContext(Dispatchers.IO) {
        try {
            val allowedNames = setOf("lexicon.db", "bigrams.ckb", "chars.ckc", "trigrams.ckt")
            val stagingDir = File(context.filesDir, "LexiconFallback-staging")
            if (stagingDir.exists()) stagingDir.deleteRecursively()
            stagingDir.mkdirs()

            val copied = mutableSetOf<String>()
            for (uri in uris) {
                val rawName = resolveDisplayName(uri) ?: continue
                val name = rawName.substringAfterLast('/')
                if (name !in allowedNames) continue
                context.contentResolver.openInputStream(uri)?.use { input ->
                    FileOutputStream(File(stagingDir, name)).use { output ->
                        input.copyTo(output)
                    }
                    copied += name
                }
            }

            if ("lexicon.db" !in copied || "bigrams.ckb" !in copied) {
                stagingDir.deleteRecursively()
                return@withContext Result.failure(
                    IllegalArgumentException("請至少選取 lexicon.db 與 bigrams.ckb")
                )
            }

            val destDir = File(context.filesDir, "LexiconFallback")
            if (destDir.exists()) destDir.deleteRecursively()
            if (!stagingDir.renameTo(destDir)) {
                stagingDir.copyRecursively(destDir, overwrite = true)
                stagingDir.deleteRecursively()
            }
            Result.success(status())
        } catch (e: Exception) {
            Result.failure(e)
        }
    }

    private fun httpGetBytes(urlStr: String, maxBytes: Int): ByteArray {
        val conn = openHttps(urlStr)
        try {
            val code = conn.responseCode
            if (code !in 200..299) {
                throw IllegalStateException("HTTP $code for $urlStr")
            }
            return readBounded(conn.inputStream, maxBytes)
        } finally {
            conn.disconnect()
        }
    }

    private fun downloadFileVerified(
        urlStr: String,
        target: File,
        expectedSize: Long,
        onBytes: (Long) -> Unit
    ): String {
        val conn = openHttps(urlStr)
        try {
            val code = conn.responseCode
            if (code !in 200..299) {
                throw IllegalStateException("HTTP $code for $urlStr")
            }
            val digest = MessageDigest.getInstance("SHA-256")
            var total = 0L
            val buf = ByteArray(64 * 1024)
            conn.inputStream.use { input ->
                FileOutputStream(target).use { output ->
                    while (true) {
                        val read = input.read(buf)
                        if (read < 0) break
                        total += read
                        if (total > expectedSize) {
                            throw SecurityException("Downloaded file exceeds manifest size")
                        }
                        digest.update(buf, 0, read)
                        output.write(buf, 0, read)
                        onBytes(total)
                    }
                }
            }
            if (total != expectedSize) {
                throw SecurityException("Downloaded size mismatch: expected $expectedSize, got $total")
            }
            return LexiconManifestVerifier.toHex(digest.digest())
        } finally {
            conn.disconnect()
        }
    }

    private fun openHttps(urlStr: String): HttpURLConnection {
        var current = URL(urlStr)
        repeat(5) {
            require(current.protocol == "https") { "Only HTTPS URLs are allowed" }
            val conn = (current.openConnection() as HttpURLConnection).apply {
                connectTimeout = 15_000
                readTimeout = 60_000
                instanceFollowRedirects = false
                setRequestProperty("User-Agent", "ChiaKey/0.1.0 (Android; f3)")
            }
            val code = conn.responseCode
            if (code in 300..399) {
                val location = conn.getHeaderField("Location")
                    ?: throw IllegalStateException("Redirect missing Location header")
                conn.disconnect()
                current = URL(current, location)
            } else {
                return conn
            }
        }
        throw IllegalStateException("Too many redirects for $urlStr")
    }

    private fun readBounded(input: InputStream, maxBytes: Int): ByteArray {
        val out = java.io.ByteArrayOutputStream()
        val buf = ByteArray(8192)
        var total = 0
        input.use {
            while (true) {
                val n = it.read(buf)
                if (n < 0) break
                total += n
                if (total > maxBytes) {
                    throw SecurityException("Response exceeds max size ($maxBytes bytes)")
                }
                out.write(buf, 0, n)
            }
        }
        return out.toByteArray()
    }
}
