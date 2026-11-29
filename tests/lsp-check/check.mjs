// Mode 1 (default): Loads a stub dumped by the test host into AngelLSP (through angelscript-mcp) and checks
// two scripts: good.as uses the host API and must have no problems; bad.as calls a name the stub does not
// declare and must be reported, which proves the stub was loaded instead of the check passing for lack of one.
//
// Mode 2 (--format-golden): Opens a golden stub directly in angel_lsp over LSP stdio, sends matching formatting
// options (plus a temporary .clang-format for options not exposed via workspace/didChangeConfiguration), requests
// textDocument/formatting, and exits non-zero if the formatted text differs from the file.
//
// usage:
//   node check.mjs <angel_lsp executable> <dumped stub>
//   node check.mjs <angel_lsp executable> --format-golden <file> --indent <n> --alignment <Left|Right|Middle> --brace <Allman|Attach>
import { spawn } from "node:child_process";
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";

function usage() {
  console.error(
    "usage:\n" +
      "  node check.mjs <angel_lsp executable> <dumped stub>\n" +
      "  node check.mjs <angel_lsp executable> --format-golden <file> --indent <n> --alignment <Left|Right|Middle> --brace <Allman|Attach>",
  );
  process.exit(2);
}

function parseArgs(argv) {
  const positionals = [];
  let formatGolden = null;
  let indent = 4;
  let alignment = "Left";
  let brace = "Allman";

  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === "--format-golden") {
      formatGolden = argv[++i];
      if (!formatGolden) usage();
    } else if (arg === "--indent") {
      const raw = argv[++i];
      indent = Number.parseInt(raw ?? "", 10);
      if (!Number.isInteger(indent) || indent <= 0) usage();
    } else if (arg === "--alignment") {
      alignment = argv[++i];
      if (!["Left", "Right", "Middle"].includes(alignment)) usage();
    } else if (arg === "--brace") {
      brace = argv[++i];
      if (!["Allman", "Attach"].includes(brace)) usage();
    } else if (arg.startsWith("-")) {
      usage();
    } else {
      positionals.push(arg);
    }
  }

  if (formatGolden !== null) {
    if (positionals.length !== 1) usage();
    return { mode: "format-golden", lspPath: positionals[0], formatGolden, indent, alignment, brace };
  }
  if (positionals.length !== 2) usage();
  return { mode: "mcp-check", lspPath: positionals[0], stubPath: positionals[1] };
}

function positionToOffset(text, pos) {
  let line = 0;
  let idx = 0;
  while (line < pos.line && idx < text.length) {
    const nl = text.indexOf("\n", idx);
    if (nl === -1) {
      idx = text.length;
      break;
    }
    idx = nl + 1;
    line++;
  }
  return Math.min(idx + pos.character, text.length);
}

function applyTextEdits(text, edits) {
  if (!Array.isArray(edits) || edits.length === 0) {
    return text;
  }
  const resolved = edits
    .map((edit) => ({
      start: positionToOffset(text, edit.range.start),
      end: positionToOffset(text, edit.range.end),
      newText: edit.newText,
    }))
    .sort((a, b) => (b.start !== a.start ? b.start - a.start : b.end - a.end));

  let result = text;
  for (const edit of resolved) {
    result = result.slice(0, edit.start) + edit.newText + result.slice(edit.end);
  }
  return result;
}

function createLspSession(lspPath) {
  const child = spawn(lspPath, [], { stdio: ["pipe", "pipe", "inherit"] });
  let buffer = Buffer.alloc(0);
  let nextId = 1;
  const pending = new Map();

  function sendRaw(payload) {
    const json = JSON.stringify(payload);
    const bytes = Buffer.byteLength(json, "utf8");
    child.stdin.write(`Content-Length: ${bytes}\r\n\r\n${json}`, "utf8");
  }

  function request(method, params) {
    const id = nextId++;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        pending.delete(id);
        reject(new Error(`LSP request '${method}' timed out`));
      }, 30_000);
      pending.set(id, {
        resolve: (value) => {
          clearTimeout(timer);
          resolve(value);
        },
        reject: (err) => {
          clearTimeout(timer);
          reject(err);
        },
      });
      sendRaw({ jsonrpc: "2.0", id, method, params });
    });
  }

  function notify(method, params) {
    sendRaw({ jsonrpc: "2.0", method, params });
  }

  child.stdout.on("data", (chunk) => {
    buffer = Buffer.concat([buffer, chunk]);
    while (true) {
      const headerEnd = buffer.indexOf("\r\n\r\n");
      if (headerEnd === -1) break;
      const header = buffer.slice(0, headerEnd).toString("ascii");
      const match = /Content-Length:\s*(\d+)/i.exec(header);
      if (!match) {
        buffer = buffer.slice(headerEnd + 4);
        continue;
      }
      const contentLength = Number.parseInt(match[1], 10);
      const totalLength = headerEnd + 4 + contentLength;
      if (buffer.length < totalLength) break;

      const body = buffer.slice(headerEnd + 4, totalLength).toString("utf8");
      buffer = buffer.slice(totalLength);
      const msg = JSON.parse(body);

      if (Object.hasOwn(msg, "id") && Object.hasOwn(msg, "method")) {
        // Server-to-client request: reply with null/empty list so the server never blocks.
        const result = msg.method === "workspace/configuration" ? [] : null;
        sendRaw({ jsonrpc: "2.0", id: msg.id, result });
      } else if (Object.hasOwn(msg, "id") && pending.has(msg.id)) {
        const entry = pending.get(msg.id);
        pending.delete(msg.id);
        if (msg.error) {
          entry.reject(new Error(msg.error.message ?? JSON.stringify(msg.error)));
        } else {
          entry.resolve(msg.result);
        }
      }
    }
  });

  child.once("exit", (code) => {
    for (const [id, entry] of pending.entries()) {
      pending.delete(id);
      entry.reject(new Error(`angel_lsp exited early with code ${code}`));
    }
  });

  const exited = new Promise((resolve) => child.once("exit", resolve));

  async function close() {
    try {
      await request("shutdown", null);
      notify("exit", null);
    } catch {
      // Ignore shutdown errors if the process already exited.
    }
    child.kill();
    await exited;
  }

  return { request, notify, close };
}

function reportDiff(expected, actual, label) {
  const expLines = expected.split("\n");
  const actLines = actual.split("\n");
  const maxLines = Math.max(expLines.length, actLines.length);
  console.error(`FAIL ${label}: angel_lsp textDocument/formatting output differs from file`);
  let shown = 0;
  for (let i = 0; i < maxLines && shown < 20; i++) {
    if (expLines[i] !== actLines[i]) {
      console.error(`  line ${i + 1}:`);
      console.error(`    file:      ${JSON.stringify(expLines[i] ?? "<EOF>")}`);
      console.error(`    formatted: ${JSON.stringify(actLines[i] ?? "<EOF>")}`);
      shown++;
    }
  }
}

async function runFormatGolden({ lspPath, formatGolden, indent, alignment, brace }) {
  const absGolden = path.resolve(formatGolden);
  const text = readFileSync(absGolden, "utf8");
  const workspace = mkdtempSync(path.join(tmpdir(), "api-dumper-format-"));
  const lsp = createLspSession(lspPath);

  try {
    writeFileSync(
      path.join(workspace, ".clang-format"),
      [
        "BasedOnStyle: LLVM",
        `IndentWidth: ${indent}`,
        `TabWidth: ${indent}`,
        "UseTab: Never",
        `BreakBeforeBraces: ${brace}`,
        `PointerAlignment: ${alignment}`,
        `ReferenceAlignment: ${alignment}`,
        "MaxEmptyLinesToKeep: 1",
        "",
      ].join("\n"),
    );

    const targetPath = path.join(workspace, path.basename(absGolden));
    copyFileSync(absGolden, targetPath);

    const rootUri = pathToFileURL(workspace).toString();
    const docUri = pathToFileURL(targetPath).toString();

    await lsp.request("initialize", {
      processId: process.pid,
      clientInfo: { name: "api-dumper-lsp-format-check" },
      rootUri,
      workspaceFolders: [{ uri: rootUri, name: path.basename(workspace) }],
      capabilities: {
        textDocument: { formatting: {} },
        workspace: { configuration: true, workspaceFolders: true },
      },
    });
    lsp.notify("initialized", {});
    lsp.notify("workspace/didChangeConfiguration", {
      settings: {
        angelscript: {
          format: {
            braceStyle: brace === "Attach" ? "kr" : "allman",
            pointerAlignment: alignment,
          },
        },
      },
    });
    lsp.notify("textDocument/didOpen", {
      textDocument: { uri: docUri, languageId: "angelscript", version: 1, text },
    });

    const edits = await lsp.request("textDocument/formatting", {
      textDocument: { uri: docUri },
      options: {
        tabSize: indent,
        insertSpaces: true,
        trimTrailingWhitespace: true,
        insertFinalNewline: true,
        trimFinalNewlines: true,
      },
    });

    const formatted = applyTextEdits(text, edits);
    if (formatted !== text) {
      reportDiff(text, formatted, path.basename(absGolden));
      return 1;
    }

    // A null or empty answer also leaves the golden unchanged, so prove the server really applies the options:
    // a copy with every indentation removed must come back as the golden.
    const probeText = text
      .split("\n")
      .map((line) => line.trimStart())
      .join("\n");
    const probePath = path.join(workspace, `probe-${path.basename(absGolden)}`);
    const probeUri = pathToFileURL(probePath).toString();
    writeFileSync(probePath, probeText);
    lsp.notify("textDocument/didOpen", {
      textDocument: { uri: probeUri, languageId: "angelscript", version: 1, text: probeText },
    });
    const probeEdits = await lsp.request("textDocument/formatting", {
      textDocument: { uri: probeUri },
      options: {
        tabSize: indent,
        insertSpaces: true,
        trimTrailingWhitespace: true,
        insertFinalNewline: true,
        trimFinalNewlines: true,
      },
    });
    if (!Array.isArray(probeEdits) || probeEdits.length === 0) {
      console.error(`FAIL ${path.basename(absGolden)}: angel_lsp returned no edits for an unindented copy`);
      return 1;
    }
    const restored = applyTextEdits(probeText, probeEdits);
    if (restored !== text) {
      reportDiff(text, restored, `${path.basename(absGolden)} (unindented copy)`);
      return 1;
    }
    console.log(`${path.basename(absGolden)}: formatting matches angel_lsp`);
    return 0;
  } finally {
    await lsp.close();
    // Windows keeps the directory locked until the server process has fully exited.
    rmSync(workspace, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
  }
}

async function runMcpCheck({ lspPath, stubPath }) {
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
  rmSync(workspace, { recursive: true, force: true });
  return failed ? 1 : 0;
}

const parsed = parseArgs(process.argv.slice(2));
const exitCode = parsed.mode === "format-golden" ? await runFormatGolden(parsed) : await runMcpCheck(parsed);
process.exit(exitCode);
