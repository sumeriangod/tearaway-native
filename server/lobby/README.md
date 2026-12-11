# Development lobby

This directory contains a lobby used by the shared runtime's protocol tests. The repository includes a local Node.js server and a Cloudflare Worker implementation.

Run `npm test` from this directory with Node.js 22.13 or later. Run `npm run local` to start the local server. The tests and local server run without installing dependencies.

The development report protocol uses a private receipt to authenticate `incident.status` lookups. The client stores receipts in its report history file.

The shipped Tearaway Native game uses [local saves and trophies](../../docs/ONLINE.md).
