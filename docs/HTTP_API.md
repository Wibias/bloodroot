# Bloodroot Index HTTP API

Bloodroot Index serves a read-only, loopback-only JSON API while the Index
service is running. It listens on `127.0.0.1:17890` by default; override the
port with `bloodroot index serve --http-port N`. The API is bound to the IPv4
loopback interface only and never accepts remote connections.

## Endpoints

### `GET /search`

Query parameters:

| Parameter | Meaning |
| --- | --- |
| `q` | Index query (URL-encoded). Supports the normal Bloodroot Index query language, e.g. `ext:rs size:>1mb infolder:C:/Users`. |
| `limit` | Maximum hits, 1–2000 (default 100). |
| `drive` | Optional drive filter such as `C:` or `C:`-style root; omit to search every loaded index. |

The response is the same JSON object used by the local pipe and `bloodroot
index search --service --json`:

```json
{
  "ok": true,
  "error": "",
  "service": "0.12.0",
  "elevated": true,
  "hits": [{"path":"C:/Users/me/report.txt","size":1234,"dir":false,"drive":"C:","modified":1767225600}],
  "limited": false,
  "took_ms": 4,
  "content_files": 0,
  "scanned_content": false,
  "drives": []
}
```

Example with PowerShell:

```powershell
$q = [uri]::EscapeDataString('ext:rs size:>1mb')
Invoke-RestMethod "http://127.0.0.1:17890/search?q=$q&limit=200"
```

or with curl:

```powershell
curl.exe "http://127.0.0.1:17890/search?q=ext%3Ars%20size%3A%3E1mb&limit=200"
```

### `GET /status` and `GET /health`

Returns the same JSON status payload as the pipe `status` command, including
each drive's state, source, counts and any error.

### Errors

Unknown paths return `404`; methods other than `GET` return `405`. All errors
use `{"ok":false,"error":"..."}` with `Content-Type: application/json`.

## Security

- Binds only to `127.0.0.1` (loopback).
- Read-only: the HTTP surface never installs, rebuilds or stops the service.
- The handler accepts only `GET` and caps requests at 16 KiB.
