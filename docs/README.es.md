# AngelScript API Dumper

**[English](../README.md)** | **[Español](README.es.md)**

[![CI](https://github.com/angelscript-tools/angelscript-api-dumper/actions/workflows/ci.yml/badge.svg)](https://github.com/angelscript-tools/angelscript-api-dumper/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](../LICENSE)

Biblioteca C++20 solo de cabecera que inspecciona un `asIScriptEngine*` en ejecución y escribe cada tipo, método, propiedad, `funcdef`, `typedef`, `enum` y global registrado por el host en un stub `.as.predefined` para [AngelLSP](https://github.com/angelscript-tools/angelscript-lsp) y [angelscript-mcp](https://github.com/angelscript-tools/angelscript-mcp). Los servidores de lenguaje y agentes de IA necesitan conocer la API exacta del host para que el análisis semántico, los diagnósticos y el autocompletado resuelvan símbolos sin un motor activo; mantener stubs a mano inevitablemente diverge de lo que el motor acepta en realidad, mientras que recorrer las tablas de registro del motor garantiza la verdad exacta sin mantenimiento manual. Los símbolos internos con `$` (como comportamientos sintéticos y fábricas `$list`) y los `funcdef` anidados en plantillas (como `array<T>::less`) se omiten para que el stub generado sea sintaxis válida de AngelScript. Las fábricas de los tipos de referencia no se listan; consulta [Compatibilidad](#compatibilidad).

## Uso

Copia [`include/angelscript-api-dumper/api_dumper.hpp`](../include/angelscript-api-dumper/api_dumper.hpp) en tu proyecto o añade este repositorio como subdirectorio de CMake:

```cmake
add_subdirectory(external/angelscript-api-dumper)
target_link_libraries(my_host PRIVATE angelscript-api-dumper::angelscript-api-dumper)
```

Incluye la cabecera y vuelca el motor después de registrar la API del host:

```cpp
#include <angelscript-api-dumper/api_dumper.hpp>
#include <cstdio>

void ExportStub(asIScriptEngine* engine)
{
    as_api_dumper::Dump(engine, stdout);
}
```

### Compilar y ejecutar las pruebas

```sh
git clone https://github.com/angelscript-tools/angelscript-api-dumper.git
cd angelscript-api-dumper
git submodule update --init
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Si se omite `-DANGELSCRIPT_SDK=<ruta>`, CMake prepara AngelScript `2.39.0` mediante `external/angelscript-engine/scripts/prepare-sdk.py` y lo compila con `external/angelscript-engine/cmake/AngelScriptEngine.cmake`.

## API

Todos los símbolos viven en `namespace as_api_dumper` dentro de [`include/angelscript-api-dumper/api_dumper.hpp`](../include/angelscript-api-dumper/api_dumper.hpp), sin estado global, sin excepciones que escapen y sin dependencias fuera de `<angelscript.h>` y la biblioteca estándar de C++20.

| Símbolo | Propósito |
| --- | --- |
| `struct Baseline` | Guarda conteos de `enum`, `typedef`, `funcdef`, tipos de objeto, propiedades globales y funciones globales a omitir. |
| `enum class Alignment` | Selecciona el espaciado alrededor de `&` y `@`: `AsRegistered`, `Left`, `Right` o `Middle`. |
| `struct DumpOptions` | Configura sangría, llaves, línea en blanco final y alineación de referencias y manejadores. |
| `Baseline Capture(asIScriptEngine* engine)` | Registra los conteos actuales para que un `Dump` posterior emita solo registros posteriores (por ejemplo, omitiendo los add-ons estándar). |
| `void Dump(asIScriptEngine* engine, std::FILE* out, const Baseline& baseline = {})` | Emite el stub `.as.predefined` en un flujo `std::FILE*` con opciones por defecto. |
| `void Dump(asIScriptEngine* engine, std::FILE* out, const Baseline& baseline, const DumpOptions& options)` | Emite el stub `.as.predefined` en un flujo `std::FILE*` usando `DumpOptions`. |
| `void Dump(asIScriptEngine* engine, std::ostream& out, const Baseline& baseline = {})` | Emite el stub `.as.predefined` en un `std::ostream` con opciones por defecto. |
| `void Dump(asIScriptEngine* engine, std::ostream& out, const Baseline& baseline, const DumpOptions& options)` | Emite el stub `.as.predefined` en un `std::ostream` usando `DumpOptions`. |

```cpp
RegisterStdString(engine);
RegisterScriptArray(engine, true);

// Omite los add-ons estándar y vuelca solo los registros propios del host.
const as_api_dumper::Baseline baseline = as_api_dumper::Capture(engine);
RegisterGameApi(engine);

std::ofstream out("game.as.predefined", std::ios::binary);
as_api_dumper::Dump(engine, out, baseline);
```

### Opciones de formato

Pasa un `DumpOptions` a la sobrecarga de cuatro argumentos de `Dump` para coincidir con el `.clang-format` de un proyecto sin posprocesar la salida. Las opciones por defecto mantienen la salida original idéntica byte a byte.

| Campo de `DumpOptions` | Por defecto | Clave `.clang-format` | Notas |
| --- | --- | --- | --- |
| `useTab` | `false` | `UseTab` | Sangría con `\t` por nivel en lugar de espacios. |
| `indentWidth` | `4` | `IndentWidth` / `TabWidth` | Espacios por nivel cuando `useTab` es `false` (`0` equivale a `4`). |
| `braceOnNewLine` | `true` | `BreakBeforeBraces` | `Allman` (`true`, `{` en línea propia) frente a `Attach` (`false`, `namespace x {`, `class X {`, `enum E {`). |
| `trailingBlankLine` | `true` | `MaxEmptyLinesToKeep` | `true` mantiene la línea en blanco final; `false` termina con un único `\n`. AngelLSP elimina los saltos finales con su propia opción `trimFinalNewlines` (por defecto `true`), así que reproducir `true` allí exige también `trimFinalNewlines: false`. |
| `referenceAlignment` | `Alignment::AsRegistered` | `ReferenceAlignment` | Reescribe el espaciado de `&` (`AsRegistered`, `Left`, `Right`, `Middle`). |
| `pointerAlignment` | `Alignment::AsRegistered` | `PointerAlignment` | Reescribe el espaciado de `@` (`AsRegistered`, `Left`, `Right`, `Middle`); `@+` no se modifica. |

```cpp
as_api_dumper::DumpOptions options;
options.indentWidth = 2;
options.braceOnNewLine = false;
options.trailingBlankLine = false;
options.referenceAlignment = as_api_dumper::Alignment::Left;
options.pointerAlignment = as_api_dumper::Alignment::Left;

std::ofstream out("game.as.predefined", std::ios::binary);
as_api_dumper::Dump(engine, out, baseline, options);
```

## Compatibilidad

Según la lectura de `angelscript.h` y `changes2.html` en el SDK `2.39.0` de AngelScript junto con [`angelscript-engine/docs/ENGINE_VERSIONS.md`](https://github.com/angelscript-tools/angelscript-engine/blob/main/docs/ENGINE_VERSIONS.md): `asITypeInfo` se introdujo en `2.31.0` y `asITypeInfo::GetUnderlyingTypeId()` se añadió en `2.39.0` (dejando obsoleto `GetTypedefTypeId()`). Las versiones anteriores a `2.39.0` usan `#if ANGELSCRIPT_VERSION >= 23900` para recurrir a `GetTypedefTypeId()`. Las versiones marcadas `yes` abajo se compilaron y probaron; el resto figura como **unverified** hasta que CI las mida.

| AngelScript | Compatible | Nota |
| --- | --- | --- |
| `2.39.0` | `yes` | Compilada y probada: MSVC 19.5 x64 Release con `/W4 /WX`. Usa `asITypeInfo::GetUnderlyingTypeId()` y valores de enum de 64 bits. |
| `2.38.0`, `2.37.0`, `2.36.1`, `2.35.1`, `2.33.0`, `2.31.0` | `yes` | Cada una compilada y probada igual. Recurre a `asITypeInfo::GetTypedefTypeId()` y a valores de enum `int` (`ANGELSCRIPT_VERSION < 23900`). |
| `2.31.1` – `2.32.0`, `2.33.1` – `2.35.0`, `2.36.0` | `unverified` | Sin compilar; las cabeceras de las versiones contiguas están cubiertas arriba. |
| `2.30.2` y anteriores | `no` | Sin `asITypeInfo`. Exporta con `WriteConfigToFile` (`add_on/scripthelper`) y convierte con `angel_lsp --convert-config <as_config.txt> [output.as.predefined]`. |

Los tipos de referencia registrados con una fábrica (`asBEHAVE_FACTORY`) aparecen con sus métodos y propiedades pero sin línea de constructor: el volcado lee los comportamientos con `GetBehaviourByIndex`, que no devuelve fábricas. `angelscript --dump-predefined` de angelscript-cli 1.4 produce la misma salida, y el volcador la mantiene byte a byte.

## Contribuir

Lee [CONTRIBUTING.md](../CONTRIBUTING.md) antes de abrir un pull request. [`tests/golden/host.as.predefined`](../tests/golden/host.as.predefined), [`tests/golden/host.left.as.predefined`](../tests/golden/host.left.as.predefined) y [`tests/golden/host.attach.as.predefined`](../tests/golden/host.attach.as.predefined) son generados por la herramienta (`angelscript_api_dumper_tests --dump <ruta> [--layout left|attach]`); regenéralos y compáralos en lugar de editarlos a mano.

## Relacionados

| Proyecto | Uso |
| --- | --- |
| [angelscript-lsp](https://github.com/angelscript-tools/angelscript-lsp) | Servidor de lenguaje y extensión de VS Code que consumen stubs `.as.predefined` |
| [angelscript-mcp](https://github.com/angelscript-tools/angelscript-mcp) | Servidor MCP para agentes de IA que trabajan con AngelScript |
| [angelscript-cli](https://github.com/angelscript-tools/angelscript-cli) | CLI independiente de AngelScript (`asc --dump-predefined`) |
| [angelscript-engine](https://github.com/angelscript-tools/angelscript-engine) | Compilaciones con parches y hashes fijados para AngelScript 2.20 a 2.39 |
| [angelscript-agent-kit](https://github.com/angelscript-tools/angelscript-agent-kit) | Skill e instalación en un paso para Claude Code, Codex, Gemini CLI y Antigravity |
| [angelscript-dap](https://github.com/angelscript-tools/angelscript-dap) | Núcleo del depurador (Debug Adapter Protocol) |
| [angelscript-debugger-example](https://github.com/angelscript-tools/angelscript-debugger-example) | Un host que muestra cómo usar el depurador |
| [angelscript-jit](https://github.com/angelscript-tools/angelscript-jit) | Compilador JIT opcional |
| [tree-sitter-angelscript](https://github.com/angelscript-tools/tree-sitter-angelscript) | Gramática de Tree-sitter que usa el servidor de lenguaje |

## Licencia

Este repositorio está bajo la [licencia MIT](../LICENSE).
