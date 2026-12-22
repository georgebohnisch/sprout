PinkMCP for Mac OS 9 - PowerPC - private LAN prototype

Copy PinkMCP to a local disk with both forks. If needed, expand PinkMCP.bin with StuffIt Expander. Keep previous apps, keys and their preferences separate. Never copy MCP TLS Server to another Mac.

The server starts stopped. Fresh settings are HTTP and no authentication. Anyone on the permitted network can control your Mac when the server is running. HTTP lets an observer read and replay traffic, including tokens, screen data, files and input. Only start it on an isolated, trusted LAN. Never forward port 19862.

Open Edit > Preferences to see the URL. Choose Start Server, confirm and use the displayed URL in a local Streamable HTTP MCP client. Stop Server disconnects clients and leaves PinkMCP open. File > Quit exits. Launch at startup is optional and opens the app with the server stopped.

For private work, stop the server and check Use HTTPS and Require bearer token. Check Date & Time and the time zone. Use Set Up Keys with 512 fresh hex digits from a trusted computer (openssl rand -hex 256). Keep the input private. A successful paste clears the classic Clipboard. Choose Create Keys, then OK. Discard the original digits. Reopen Preferences, export PinkMCP.pem and verify its SHA-256 certificate fingerprint against both lines here before trusting it. Map pink-mac.home.arpa to the current IP on the client and use the displayed HTTPS URL. Use Show while stopped to get the bearer token privately. Send the token only in the Authorization header.

Refresh the client's tool list. Use ping, screenshot and other short tool names. The old classic_mac_ names are no longer accepted.

Window > Request Log saves summaries on local disk. Capture Bodies also saves full incoming requests, including private text and files, without encryption until you confirm Clear Log. Check free space. Double-click a row or choose View Request. Copy All copies the full body. Use Next and Previous to change pages. Disabling capture or quitting retains prior entries. The Clipboard is separate.

See docs/pink-mac.md for configuration, certificate checks and recovery.
