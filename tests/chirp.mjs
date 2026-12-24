// Load the same pairing and audio modules as the Hub's Settings panel.
import { readFileSync } from "node:fs";

const root = process.argv[2];
const { loadPairingModules } = await import(root + "/cmd/evener-hub/frontend/scripts/pairingModules.mjs");
const server = await loadPairingModules();
try {
  const pairing = await server.ssrLoadModule(root + "/appwire-client/typescript/pairing.ts");
  const audio = await server.ssrLoadModule("/src/panes/settings/sections/devicePairing/audio.ts");
  const invitation = JSON.parse(readFileSync(0, "utf8"));
  const samples = audio.encodeAudio(pairing.encodeInvitation(invitation));
  process.stdout.write(Buffer.from(Int16Array.from(samples, value => Math.round(value * 32767)).buffer));
} finally {
  await server.close();
}
