Sprout for Mac OS 9 - PowerPC MCP server

Transfer Sprout-@CLASSIC_VERSION@.bin intact to your Mac. Expand it on the local hard disk with StuffIt Expander and open Sprout.

The server starts stopped by default. Fresh settings are HTTP and no authentication. Anyone on the permitted network can control your Mac when the server is running. HTTP lets an observer read and replay traffic, including tokens, screen data, files and input. Only start it on an isolated, trusted LAN. Never forward the server port.

Connected clients can run AppleScript with your privileges. Enable HTTPS with a bearer token before starting. Script source is logged. Do not include secrets in scripts.

Use the plain URL in Server Status in a local Streamable HTTP MCP client. Command-C copies it. Start Server starts immediately on the selected network. Stop Server disconnects clients and leaves Sprout open. File > Quit exits.

In Edit > Preferences, Launch at startup opens the app when the Mac starts. Start server on launch starts listening with your saved settings when the app opens. Both default to off. Select both and click OK to run at startup. Stop Server leaves the server stopped until a manual start or the next launch. If the network changes, restart the server locally.

To change the default port (19862), stop the server and choose Edit > Preferences. Enter a decimal Port from 1 to 65535. Choose OK, start the server and update your client's URL.

To change the icon while the server runs, choose Edit > Preferences > Appearance. Select a design or Restore Default, then click OK. The choice applies to this copy on a writable local disk. Quit and reopen Sprout to refresh the Application menu.

For private work, stop the server, choose Edit > Preferences and check Use HTTPS and Require bearer token. Check Date & Time and the time zone. Use Set Up Keys with 512 fresh hex digits from a trusted computer (openssl rand -hex 256). Keep the input private. A successful paste clears the classic Clipboard. Choose Create Keys, then OK. Discard the original digits. Reopen Preferences, export Sprout.pem and verify its SHA-256 certificate fingerprint against both lines in Preferences before trusting it. Map pink-mac.home.arpa to the current IP on the client and use the displayed HTTPS URL. Use Show while stopped to get the bearer token privately. Send the token only in the Authorization header. Keep MCP TLS Server on this Mac. Never copy it to another Mac.

Edit > Preferences > Updates has Automatically check for updates on by default. Sprout checks GitHub at launch and once a day while open. File > Check for Updates (Command-U) checks now. If prompted, stop the server and use Set Up Keys once as described above. You can keep HTTP selected. Checks and downloads always use HTTPS and send no MCP credentials.

Click the underlined version notice in Server Status to open Updates. Download saves the release to a location you choose. Sprout checks the size, SHA-256 and MacBinary header before saving the file. Copy Link copies the release page address even when the Mac is offline.

Try ping to check the connection, get_status for a summary of the Mac, and get_front_state to see the front application and its controls.

Show Log or Window > Request Log opens the log. Double-click a row or choose View Request. Copy Error copies the error text. Choose Request for formatted JSON. Command-C copies selected text. Copy All copies the full saved request. Use Next and Previous to change pages.

Sprout saves accepted requests as plaintext in the local Preferences folder, even when the log window is closed. Requests can contain private text and files. HTTP headers and rejected bodies are excluded. Entries persist until you confirm Clear Log. Check free disk space regularly.

See docs/sprout.md for configuration, certificate checks and recovery.
