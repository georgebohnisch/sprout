PinkMCP for Mac OS 9 - private HTTPS test on Pink Mac

1. In Finder, copy PinkMCP and MCP Identity together to a new
   folder on Pink Mac's own hard disk. Leave the old ClassicMCP
   in its original folder. Do not run either from the share.
   If PinkMCP appears as a document, use StuffIt Expander to
   decode PinkMCP.bin locally. Keep MCP Identity next to the app.
   You can disconnect the share.

2. Check Date & Time and the time zone. Open PinkMCP.
   On Vega, open the private Unlock Code.txt in the Pink Mac
   folder under Library/Application Support/Classic MCP Native.
   Type all 8 groups into PinkMCP. Spaces are optional. Press
   Return. Keep this code on Vega. Never put it on the share.

3. Click Allow Control only when you trust the operator on Vega.
   This grants full access including screen, keyboard, clipboard,
   files and applications. Sharing stays on until you choose
   Stop & Quit or press Command-Q in PinkMCP.

4. Give the operator the current IP shown by PinkMCP. The client
   checks the certificate for pink-mac.home.arpa even if that
   IP changes. An address change stops sharing. Verify the
   network, allow control again and use the new address.

5. Request Log shows local time, client IP, tool and result.
   Hide Log keeps collecting. Use Window > Request Log to
   bring it forward. Clear Log removes completed entries.
   The last 128 entries stay in memory only. Quit clears them.

Use on a trusted private network with Vega in the same /24 only.
Never port-forward to this Mac. Do not run two control apps.
Each unlock uses one of 256 sets of random bytes. Do not delete
MCP TLS files in Preferences, copy this identity to another Mac
or restore old state. Request fresh enrollment after restoring a
backup, on expiry, or if you run out of unlocks.
