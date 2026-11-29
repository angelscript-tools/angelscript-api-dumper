// Loads a stub dumped by the test host into AngelLSP (through angelscript-mcp) and checks two scripts:
// good.as uses the host API and must have no problems; bad.as calls a name the stub does not declare
// and must be reported, which proves the stub was loaded instead of the check passing for lack of one.
//
// usage: node check.mjs <angel_lsp executable> <dumped stub>
import { copyFileSync, mkdirSync, mkdtempSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";

const [lspPath, stubPath] = process.argv.slice(2);
if (!lspPath || !stubPath) {
  console.error("usage: node check.mjs <angel_lsp executable> <dumped stub>");
  process.exit(2);
}

const here = path.dirname(fileURLToPath(import.meta.url));
const mcpEntry = path.join(here, "node_modules", "@angelscript-tools", "mcp", "dist", "index.js");

const workspace = mkdtempSync(path.join(tmpdir(), "api-dumper-check-"));
mkdirSync(path.join(workspace, "scripts"));
copyFileSync(stubPath, path.join(workspace, "host.as.predefined"));
for (const name of ["good.as", "bad.as"]) {
  copyFileSync(path.join(here, "scripts", name), path.join(workspace, "scripts", name));
}
writeFileSync(path.join(workspace, "angelscript.rules.json"), "{}\n");

const transport = new StdioClientTransport({
  command: process.execPath,
  args: [mcpEntry, "--root", workspace, "--lsp-path", lspPath],
  stderr: "inherit",
});
const client = new Client({ name: "api-dumper-lsp-check", version: "0.0.0" });
await client.connect(transport);

async function check(file) {
  const result = await client.callTool({
    name: "angelscript_check",
    arguments: { paths: [`scripts/${file}`], min_severity: "error", limit: 50 },
  });
  return result.content.filter((part) => part.type === "text").map((part) => part.text).join("\n");
}

let failed = false;
const good = await check("good.as");
console.log(`good.as: ${good.trim()}`);
if (!/No problems found/.test(good)) {
  console.error("FAIL good.as: the host API from the dumped stub should resolve with no problems");
  failed = true;
}
const bad = await check("bad.as");
console.log(`bad.as: ${bad.trim()}`);
if (!/missingHostFunction/.test(bad)) {
  console.error("FAIL bad.as: the undeclared name was not reported, so the stub may not have been loaded");
  failed = true;
}
await client.close();
process.exit(failed ? 1 : 0);
