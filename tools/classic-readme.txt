Sprout for Mac OS 9 - PowerPC MCP server

Quit the previous app after disabling Launch at startup in its Preferences. Expand Sprout-@CLASSIC_VERSION@.bin on the local hard disk with StuffIt Expander. Open Sprout. Existing 0.4.9 through 0.5.3 settings, certificates and logs stay in place. Re-enable startup if desired. Never copy MCP TLS Server to another Mac.

The server starts stopped by default. Fresh settings are HTTP and no authentication. Anyone on the permitted network can control your Mac when the server is running. HTTP lets an observer read and replay traffic, including tokens, screen data, files and input. Only start it on an isolated, trusted LAN. Never forward the server port.

Connected clients can run AppleScript with your privileges. Enable HTTPS with a bearer token before starting. Script source is logged. Do not include secrets in scripts.

Use the plain URL in Server Status in a local Streamable HTTP MCP client. Command-C copies it. Start Server starts immediately on the selected network. Stop Server disconnects clients and leaves Sprout open. File > Quit exits.

In Edit > Preferences, Launch at startup opens the app when the Mac starts. Start server on launch starts listening with your saved settings when the app opens. Both default to off. Select both and click OK to run at startup. Stop Server leaves the server stopped until a manual start or the next launch. If the network changes, restart the server locally.

To change the default port (19862), stop the server and choose Edit > Preferences. Enter a decimal Port from 1 to 65535. Choose OK, start the server and update your client's URL.

To change the icon while the server runs, choose Edit > Preferences > Appearance. Select a design or Restore Default, then click OK. The choice applies to this copy on a writable local disk. Quit and reopen Sprout to refresh the Application menu.

For private work, stop the server, choose Edit > Preferences and check Use HTTPS and Require bearer token. Check Date & Time and the time zone. Use Set Up Keys with 512 fresh hex digits from a trusted computer (openssl rand -hex 256). Keep the input private. A successful paste clears the classic Clipboard. Choose Create Keys, then OK. Discard the original digits. Reopen Preferences, export Sprout.pem and verify its SHA-256 certificate fingerprint against both lines in Preferences before trusting it. Map pink-mac.home.arpa to the current IP on the client and use the displayed HTTPS URL. Use Show while stopped to get the bearer token privately. Send the token only in the Authorization header.

Edit > Preferences > Updates has Automatically check for updates on by default. Sprout checks GitHub at launch and once a day while open. File > Check for Updates (Command-U) checks now. If prompted, stop the server and use Set Up Keys once as described above. You can keep HTTP selected. Checks and downloads always use HTTPS and send no MCP credentials.

Click the underlined version notice in Server Status to open Updates. Choose Download to save the latest release. Use a new filename. Sprout checks the size, SHA-256 and MacBinary header before saving the file under that name. Open it with StuffIt Expander when you are ready to upgrade. Copy Link gives you the release page even when the Mac is offline.

Refresh the client's tool list. Use get_status instead of heartbeat or get_about. Remove list_targets and omit target. Try get_front_state, ping, list_extensions, list_control_panels, list_scripting_additions, list_fonts, get_network_info, screenshot, wait_for_volume and other short tool names. The old classic_mac_ names are no longer accepted.

Show Log or Window > Request Log opens the log. Even when hidden, Sprout automatically saves accepted requests, including private text and files, on local disk without encryption until you confirm Clear Log. Rejected requests retain only diagnostic metadata. HTTP headers are excluded. Check free space. Double-click a row or choose View Request. Copy Error copies the error text. Choose Request for formatted JSON. Command-C copies selected text. Copy All copies the full original request. Use Next and Previous to change pages. Quit retains prior entries. The Clipboard is separate.

See docs/sprout.md for configuration, certificate checks and recovery.
