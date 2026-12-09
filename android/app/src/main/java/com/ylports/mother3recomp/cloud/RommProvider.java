package com.ylports.mother3recomp.cloud;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.IOException;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.time.OffsetDateTime;
import java.time.format.DateTimeParseException;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.function.Supplier;

/**
 * RomM (https://github.com/rommapp/romm) save sync.
 *
 * The device pairs through RomM's device authorization flow: it shows a short
 * code, the player approves it in RomM's web UI, and the device receives a
 * client token bound to a RomM device record. Saves are attached to the ROM
 * in the player's RomM library, found by SHA-1: the player's library may hold
 * any supported translation, the HQ audio image or the Japanese ROM the app
 * patched, so every candidate is tried in turn.
 */
public final class RommProvider implements CloudProvider {
    /** Folder name RomM files this client's uploads under. */
    static final String EMULATOR = "mother3recomp";
    private static final String[] SCOPES = {
        "roms.read", "assets.read", "assets.write", "devices.read", "devices.write",
    };

    private final String baseUrl;
    private final String token;
    private final String deviceId;
    /** Names the game in {@link #stateKey()}; kept stable across app updates. */
    private final String stateSha1;
    /** SHA-1s to look the game up by, most likely first; computed only when needed. */
    private final Supplier<List<String>> lookupSha1s;
    private final String fileName;
    private String romId;

    public RommProvider(String baseUrl, String token, String deviceId, String stateSha1,
                        Supplier<List<String>> lookupSha1s, String fileName, String cachedRomId) {
        this.baseUrl = baseUrl;
        this.token = token;
        this.deviceId = deviceId;
        this.stateSha1 = stateSha1;
        this.lookupSha1s = lookupSha1s;
        this.fileName = fileName;
        this.romId = cachedRomId;
    }

    /** Looks the game up by one SHA-1, which also names its sync state. */
    public RommProvider(String baseUrl, String token, String deviceId, String romSha1,
                        String fileName, String cachedRomId) {
        this(baseUrl, token, deviceId, romSha1, () -> Collections.singletonList(romSha1),
            fileName, cachedRomId);
    }

    // ── Pairing ──────────────────────────────────────────────────────────────

    public static final class Pairing {
        public final String deviceCode;
        public final String userCode;
        /** Page the player opens (on a phone or PC) to approve the device. */
        public final String verificationUrl;
        public final int intervalSeconds;
        public final int expiresInSeconds;

        Pairing(String deviceCode, String userCode, String verificationUrl, int interval,
                int expiresIn) {
            this.deviceCode = deviceCode;
            this.userCode = userCode;
            this.verificationUrl = verificationUrl;
            this.intervalSeconds = interval;
            this.expiresInSeconds = expiresIn;
        }
    }

    /** Result of one poll: token != null once approved; otherwise see {@link #state}. */
    public static final class PairingPoll {
        public enum State { PENDING, SLOW_DOWN, APPROVED, DENIED, EXPIRED }

        public final State state;
        public final String token;
        public final String deviceId;

        PairingPoll(State state, String token, String deviceId) {
            this.state = state;
            this.token = token;
            this.deviceId = deviceId;
        }
    }

    public static Pairing startPairing(String baseUrl, String deviceIdentifier,
                                       String deviceName, String clientVersion)
            throws IOException {
        JSONObject body = new JSONObject();
        try {
            body.put("client_device_identifier", deviceIdentifier);
            body.put("name", deviceName);
            body.put("client", "Mother3Recomp");
            body.put("platform", "android");
            body.put("client_version", clientVersion);
            JSONArray scopes = new JSONArray();
            for (String scope : SCOPES) scopes.put(scope);
            body.put("requested_scopes", scopes);
        } catch (JSONException impossible) {
            throw new IOException(impossible);
        }
        CloudHttp.Response response =
            CloudHttp.postJson(baseUrl + "/api/auth/device/init", null, body);
        if (response.status == 404) {
            throw new IOException("This RomM server does not support device pairing; "
                + "update RomM.");
        }
        if (response.status == 429) {
            // RomM 5.5+ limits how many pairing flows one IP address can start.
            throw new IOException("RomM is refusing new pairing requests for now; "
                + "wait a few minutes and try again.");
        }
        JSONObject json = response.check("Pairing").json();
        try {
            return new Pairing(json.getString("device_code"), json.getString("user_code"),
                baseUrl + json.getString("verification_path_complete"),
                json.optInt("interval", 5), json.optInt("expires_in", 600));
        } catch (JSONException error) {
            throw new IOException("Unexpected pairing response from RomM");
        }
    }

    public static PairingPoll pollPairing(String baseUrl, String deviceCode) throws IOException {
        JSONObject body = new JSONObject();
        try {
            body.put("device_code", deviceCode);
        } catch (JSONException impossible) {
            throw new IOException(impossible);
        }
        CloudHttp.Response response =
            CloudHttp.postJson(baseUrl + "/api/auth/device/token", null, body);
        if (response.ok()) {
            JSONObject json = response.json();
            try {
                return new PairingPoll(PairingPoll.State.APPROVED,
                    json.getString("access_token"), json.getString("device_id"));
            } catch (JSONException error) {
                throw new IOException("Unexpected token response from RomM");
            }
        }
        String detail = response.errorMessage();
        switch (detail) {
            case "authorization_pending": return new PairingPoll(PairingPoll.State.PENDING, null, null);
            case "slow_down": return new PairingPoll(PairingPoll.State.SLOW_DOWN, null, null);
            case "access_denied": return new PairingPoll(PairingPoll.State.DENIED, null, null);
            case "expired_token": return new PairingPoll(PairingPoll.State.EXPIRED, null, null);
            default:
                if (response.status == 429) {
                    return new PairingPoll(PairingPoll.State.SLOW_DOWN, null, null);
                }
                throw new IOException("Pairing failed: " + detail);
        }
    }

    // ── Library ──────────────────────────────────────────────────────────────

    /** RomM's id for this game, looked up by SHA-1 (cached by the caller). */
    public String romId() throws IOException {
        if (romId != null) return romId;
        List<String> tried = new ArrayList<>();
        for (String sha1 : lookupSha1s.get()) {
            if (sha1 == null || sha1.isEmpty() || tried.contains(sha1)) continue;
            tried.add(sha1);
            CloudHttp.Response response = CloudHttp.get(
                baseUrl + "/api/roms/by-hash?sha1_hash=" + enc(sha1), token);
            if (response.status == 404) continue;
            authCheck(response);
            JSONObject rom = response.check("Looking up the game").json();
            romId = String.valueOf(rom.optLong("id"));
            return romId;
        }
        throw new IOException("MOTHER 3 is not in your RomM library (no ROM with SHA-1 "
            + String.join(" or ", tried) + "). Add the ROM file you play to RomM and "
            + "scan the library.");
    }

    @Override public String hashAlgorithm() {
        return "MD5";
    }

    @Override public String stateKey() {
        return "romm|" + baseUrl + "|" + stateSha1;
    }

    @Override public RemoteSave latest() throws IOException {
        CloudHttp.Response response = CloudHttp.get(baseUrl + "/api/saves?rom_id="
            + enc(romId()) + "&device_id=" + enc(deviceId), token);
        authCheck(response);
        JSONArray saves = response.check("Listing cloud saves").jsonArray();
        RemoteSave newest = null;
        OffsetDateTime newestTime = null;
        for (int i = 0; i < saves.length(); ++i) {
            JSONObject save = saves.optJSONObject(i);
            if (save == null || save.optBoolean("missing_from_fs", false)) continue;
            // Only files a GBA flash 512 Kbit save can come from (see SaveSync).
            if (!SaveSync.isPlausibleSaveSize(save.optLong("file_size_bytes", -1))) continue;
            String updated = save.optString("updated_at", "");
            OffsetDateTime time = parseTime(updated);
            if (newest == null || (time != null && (newestTime == null || time.isAfter(newestTime)))) {
                String hash = save.isNull("content_hash") ? null
                    : save.optString("content_hash", null);
                newest = new RemoteSave(String.valueOf(save.optLong("id")), 0,
                    hash == null || hash.isEmpty() ? null : hash.toLowerCase(), updated);
                newestTime = time;
            }
        }
        return newest;
    }

    @Override public byte[] download(RemoteSave save) throws IOException {
        // optimistic=false: RomM records that this device holds the save only
        // once it passed its checks and is on disk (see downloaded()).
        CloudHttp.Response response = CloudHttp.get(baseUrl + "/api/saves/" + enc(save.id)
            + "/content?device_id=" + enc(deviceId) + "&optimistic=false", token);
        authCheck(response);
        return response.check("Downloading the cloud save").body;
    }

    @Override public void downloaded(RemoteSave save) {
        try {
            JSONObject body = new JSONObject().put("device_id", deviceId);
            CloudHttp.postJson(baseUrl + "/api/saves/" + enc(save.id) + "/downloaded", token, body);
        } catch (JSONException | IOException ignored) {
            // Bookkeeping only: the next upload may then ask the player to choose.
        }
    }

    @Override public RemoteSave upload(byte[] data, RemoteSave base, boolean replace)
            throws IOException {
        String md5 = SaveSync.hex(SaveSync.digest("MD5", data));
        List<CloudHttp.Part> parts = new ArrayList<>();
        parts.add(CloudHttp.Part.file("saveFile", fileName, data));
        // Without overwrite, RomM refuses (409) a save that another device
        // replaced since this one last synced it: the window between latest()
        // and this upload. Only the player's explicit choice replaces it.
        CloudHttp.Response response = CloudHttp.multipart(baseUrl + "/api/saves?rom_id="
            + enc(romId()) + "&emulator=" + EMULATOR + "&device_id=" + enc(deviceId)
            + "&overwrite=" + replace + "&content_hash=" + md5, token, parts);
        authCheck(response);
        if (response.status == 409) {
            throw new ConflictException("Another device uploaded a newer save.");
        }
        JSONObject save = response.check("Uploading the save").json();
        String hash = save.isNull("content_hash") ? md5 : save.optString("content_hash", md5);
        return new RemoteSave(String.valueOf(save.optLong("id")), 0, hash.toLowerCase(),
            save.optString("updated_at", ""));
    }

    private static void authCheck(CloudHttp.Response response) throws IOException {
        if (response.status == 401 || response.status == 403) {
            throw new IOException("RomM rejected the device token; pair the device again.");
        }
    }

    private static OffsetDateTime parseTime(String value) {
        try {
            return OffsetDateTime.parse(value);
        } catch (DateTimeParseException error) {
            return null;
        }
    }

    static String enc(String value) {
        try {
            return URLEncoder.encode(value, StandardCharsets.UTF_8.name());
        } catch (java.io.UnsupportedEncodingException impossible) {
            throw new IllegalStateException(impossible);
        }
    }
}
