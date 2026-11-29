#pragma once

#include <angelscript.h>

#include <charconv>
#include <cstdio>
#include <map>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(ANGELSCRIPT_VERSION) && ANGELSCRIPT_VERSION < 23100
#error "angelscript-api-dumper requires AngelScript 2.31.0 or later (asITypeInfo)."
#endif

#ifdef AS_USE_NAMESPACE
namespace as_api_dumper
{
// With AS_USE_NAMESPACE the SDK types live in AngelScript; bring them in without touching the host's scope.
using namespace ::AngelScript;
}
#endif

namespace as_api_dumper
{

/**
 * @brief Registry entry counts recorded at a point in time so Dump() can skip earlier registrations.
 */
struct Baseline
{
    asUINT enums = 0;            ///< Number of registered enums to skip.
    asUINT typedefs = 0;         ///< Number of registered typedefs to skip.
    asUINT funcdefs = 0;         ///< Number of registered funcdefs to skip.
    asUINT objectTypes = 0;      ///< Number of registered object types to skip.
    asUINT globalProperties = 0; ///< Number of registered global properties to skip.
    asUINT globalFunctions = 0;  ///< Number of registered global functions to skip.
};

/**
 * @brief Spacing around `&` (references) or `@` (object handles) in emitted declarations.
 */
enum class Alignment
{
    AsRegistered, ///< Keep declaration spacing exactly as returned by the AngelScript SDK.
    Left,         ///< Attach to the preceding type: `T& in x`, `T@ x`.
    Right,        ///< Attach to the following token or identifier: `T &in x`, `T @x`.
    Middle        ///< Space on both sides: `T & in x`, `T @ x`.
};

/**
 * @brief Formatting options controlling indentation, brace placement, trailing newlines, and `&`/`@` alignment.
 */
struct DumpOptions
{
    bool useTab = false;                                    ///< Indent with one tab per level instead of spaces.
    unsigned indentWidth = 4;                               ///< Spaces per level when useTab is false (`0` -> `4`).
    bool braceOnNewLine = true;                             ///< Place `{` on its own line (`Allman`) vs attached.
    bool trailingBlankLine = true;                          ///< Keep the trailing blank line; false ends with `\n`.
    Alignment referenceAlignment = Alignment::AsRegistered; ///< Spacing around `&`.
    Alignment pointerAlignment = Alignment::AsRegistered;   ///< Spacing around `@`.
};

namespace detail
{

inline bool IsIdentifierStart(char ch) noexcept
{
    const auto uc = static_cast<unsigned char>(ch);
    return (uc >= 'A' && uc <= 'Z') || (uc >= 'a' && uc <= 'z') || uc == '_' || uc >= 0x80;
}

inline bool IsIdentifierContinue(char ch) noexcept
{
    const auto uc = static_cast<unsigned char>(ch);
    return IsIdentifierStart(ch) || (uc >= '0' && uc <= '9');
}

inline bool IsHorizontalSpace(char ch) noexcept
{
    return ch == ' ' || ch == '\t';
}

inline bool IsClosingOrSeparatorAfterDeclarator(char ch) noexcept
{
    return ch == ')' || ch == ',' || ch == ';' || ch == '>' || ch == ']' || ch == '.' || ch == '(' ||
           ch == '\n' || ch == '\r';
}

inline bool NeedsSpaceBeforeDeclarator(const std::string& out, char symbol, Alignment align) noexcept
{
    if (align != Alignment::Right && align != Alignment::Middle)
    {
        return false;
    }
    if (out.empty())
    {
        return false;
    }
    const char prev = out.back();
    if (prev == '\n' || prev == '\r' || prev == '(' || prev == '[' || prev == '<' || prev == ',')
    {
        return false;
    }
    if (symbol == '@' && prev == '@')
    {
        return false;
    }
    return true;
}

inline bool NeedsSpaceAfterDeclarator(char symbol, char nextChar, Alignment align) noexcept
{
    if (nextChar == '\0' || IsClosingOrSeparatorAfterDeclarator(nextChar))
    {
        return false;
    }
    if (nextChar == '@')
    {
        return false;
    }
    if (symbol == '@' && nextChar == '&')
    {
        return false;
    }
    if (nextChar == '=')
    {
        return true;
    }
    return align == Alignment::Left || align == Alignment::Middle;
}

inline std::size_t CopyQuotedLiteral(std::string_view text, std::size_t pos, std::string& out)
{
    const char quote = text[pos];
    out.push_back(quote);
    ++pos;
    while (pos < text.size())
    {
        const char ch = text[pos];
        out.push_back(ch);
        ++pos;
        if (ch == '\\' && pos < text.size())
        {
            out.push_back(text[pos]);
            ++pos;
            continue;
        }
        if (ch == quote)
        {
            break;
        }
    }
    return pos;
}

inline std::size_t CopyIdentifier(std::string_view text, std::size_t pos, std::string& out)
{
    const std::size_t start = pos;
    ++pos;
    while (pos < text.size() && IsIdentifierContinue(text[pos]))
    {
        ++pos;
    }
    out.append(text.substr(start, pos - start));
    return pos;
}

inline std::size_t AppendAlignedDeclarator(std::string_view text,
                                           std::size_t pos,
                                           const DumpOptions& options,
                                           std::string& out)
{
    const char ch = text[pos];
    const Alignment align = (ch == '&') ? options.referenceAlignment : options.pointerAlignment;
    if (align == Alignment::AsRegistered)
    {
        out.push_back(ch);
        return pos + 1;
    }

    while (!out.empty() && IsHorizontalSpace(out.back()))
    {
        out.pop_back();
    }
    if (NeedsSpaceBeforeDeclarator(out, ch, align))
    {
        out.push_back(' ');
    }
    out.push_back(ch);
    ++pos;

    std::size_t nextNonSpace = pos;
    while (nextNonSpace < text.size() && IsHorizontalSpace(text[nextNonSpace]))
    {
        ++nextNonSpace;
    }
    const char nextChar = (nextNonSpace < text.size()) ? text[nextNonSpace] : '\0';
    if (ch == '@' && nextChar == '&' && options.referenceAlignment == Alignment::AsRegistered)
    {
        return pos;
    }
    if (NeedsSpaceAfterDeclarator(ch, nextChar, align))
    {
        out.push_back(' ');
    }
    return nextNonSpace;
}

/**
 * @brief Copies a default argument expression verbatim, up to the `,` or `)` that ends the parameter.
 * @param[in] text Declaration text.
 * @param[in] pos Index just after the `=` that starts the expression.
 * @param[in,out] out Receives the copied expression.
 * @return Index of the terminating `,` or `)`, or the end of @p text.
 */
inline std::size_t CopyDefaultExpression(std::string_view text, std::size_t pos, std::string& out)
{
    int depth = 0;
    while (pos < text.size())
    {
        const char ch = text[pos];
        if (text.compare(pos, 3, "\"\"\"") == 0)
        {
            const std::size_t close = text.find("\"\"\"", pos + 3);
            const std::size_t end = (close == std::string_view::npos) ? text.size() : close + 3;
            out.append(text.substr(pos, end - pos));
            pos = end;
            continue;
        }
        if (ch == '"' || ch == '\'')
        {
            pos = CopyQuotedLiteral(text, pos, out);
            continue;
        }
        if (ch == '(' || ch == '[' || ch == '{')
        {
            ++depth;
        }
        else if (ch == ')' || ch == ']' || ch == '}')
        {
            if (depth == 0)
            {
                break;
            }
            --depth;
        }
        else if (ch == ',' && depth == 0)
        {
            break;
        }
        out.push_back(ch);
        ++pos;
    }
    return pos;
}

/**
 * @brief Rewrites spacing around `&` and `@` outside identifiers in a declaration according to @p options.
 * @param[in] declaration Declaration text returned by the AngelScript SDK.
 * @param[in] options Layout options specifying `referenceAlignment` and `pointerAlignment`.
 * @return Aligned declaration text, or @p declaration unchanged when both alignments are `Alignment::AsRegistered`.
 * @note Default argument expressions are copied verbatim, so a bitwise `&` or a string literal keeps its spelling.
 */
inline std::string ApplyAlignment(std::string_view declaration, const DumpOptions& options)
{
    if (options.referenceAlignment == Alignment::AsRegistered && options.pointerAlignment == Alignment::AsRegistered)
    {
        return std::string(declaration);
    }

    std::string out;
    out.reserve(declaration.size() + 8);

    std::size_t i = 0;
    const std::size_t len = declaration.size();
    while (i < len)
    {
        const char ch = declaration[i];
        if (ch == '"' || ch == '\'')
        {
            i = CopyQuotedLiteral(declaration, i, out);
        }
        else if (IsIdentifierStart(ch))
        {
            i = CopyIdentifier(declaration, i, out);
        }
        else if (ch == '=')
        {
            out.push_back(ch);
            i = CopyDefaultExpression(declaration, i + 1, out);
        }
        else if (ch == '&' && i + 1 < len && declaration[i + 1] == '&')
        {
            out.append("&&");
            i += 2;
        }
        else if (ch == '@' && i + 1 < len && declaration[i + 1] == '+')
        {
            out.append("@+");
            i += 2;
        }
        else if (ch == '&' || ch == '@')
        {
            i = AppendAlignedDeclarator(declaration, i, options, out);
        }
        else
        {
            out.push_back(ch);
            ++i;
        }
    }

    return out;
}

} // namespace detail

/**
 * @brief Records the current registration counts on an AngelScript engine.
 * @param[in] engine Initialized AngelScript engine to inspect, or nullptr.
 * @return Baseline holding the current counts, or all zeroes when @p engine is nullptr.
 */
inline Baseline Capture(asIScriptEngine* engine) noexcept
{
    Baseline baseline;
    if (engine == nullptr)
    {
        return baseline;
    }
    baseline.enums = engine->GetEnumCount();
    baseline.typedefs = engine->GetTypedefCount();
    baseline.funcdefs = engine->GetFuncdefCount();
    baseline.objectTypes = engine->GetObjectTypeCount();
    baseline.globalProperties = engine->GetGlobalPropertyCount();
    baseline.globalFunctions = engine->GetGlobalFunctionCount();
    return baseline;
}

namespace detail
{

struct EnumValue
{
    std::string name;
    long long value = 0;
};

struct EnumDef
{
    std::string name;
    std::vector<EnumValue> values;
};

struct ClassDef
{
    std::string header;
    std::vector<std::string> properties;
    std::vector<std::string> methods;
};

struct NamespaceContent
{
    std::vector<EnumDef> enums;
    std::vector<std::string> typedefs;
    std::vector<std::string> funcdefs;
    std::vector<ClassDef> classes;
    std::vector<std::string> properties;
    std::vector<std::string> functions;
};

using NamespaceMap = std::map<std::string, NamespaceContent>;

inline bool ContainsInternalMarker(const char* str) noexcept
{
    if (str == nullptr)
    {
        return false;
    }
    return std::string_view(str).find('$') != std::string_view::npos;
}

inline std::string EnsureTrailingSemicolon(std::string text)
{
    if (text.empty() || text.back() != ';')
    {
        text += ';';
    }
    return text;
}

inline std::string SafeNamespace(const char* rawNs)
{
    return rawNs != nullptr ? std::string(rawNs) : std::string();
}

inline std::pair<std::size_t, std::size_t> FindIdentifierBeforeParen(std::string_view decl) noexcept
{
    const std::size_t parenPos = decl.find('(');
    if (parenPos == std::string_view::npos)
    {
        return {std::string_view::npos, std::string_view::npos};
    }

    std::size_t nameEnd = parenPos;
    while (nameEnd > 0 && (decl[nameEnd - 1] == ' ' || decl[nameEnd - 1] == '\t'))
    {
        --nameEnd;
    }

    std::size_t nameStart = nameEnd;
    while (nameStart > 0 && decl[nameStart - 1] != ' ' && decl[nameStart - 1] != '\t' &&
           decl[nameStart - 1] != '*' && decl[nameStart - 1] != '&')
    {
        --nameStart;
    }

    return {nameStart, nameEnd};
}

inline std::string StripNamespacePrefix(std::string decl, std::string_view ns)
{
    if (ns.empty())
    {
        return decl;
    }

    const auto [nameStart, nameEnd] = FindIdentifierBeforeParen(decl);
    if (nameStart == std::string_view::npos)
    {
        return decl;
    }

    const std::string_view qualifiedName(decl.data() + nameStart, nameEnd - nameStart);
    const std::string expectedPrefix = std::string(ns) + "::";
    if (qualifiedName.rfind(expectedPrefix, 0) == 0)
    {
        decl.erase(nameStart, expectedPrefix.size());
    }
    return decl;
}

inline std::pair<std::string, std::string> SplitNamespaceFromDecl(std::string decl)
{
    std::string ns;
    const auto [nameStart, nameEnd] = FindIdentifierBeforeParen(decl);
    if (nameStart == std::string_view::npos)
    {
        return {std::move(decl), std::move(ns)};
    }

    const std::string_view qualifiedName(decl.data() + nameStart, nameEnd - nameStart);
    const std::size_t colonPos = qualifiedName.rfind("::");
    if (colonPos != std::string_view::npos)
    {
        ns.assign(qualifiedName.substr(0, colonPos));
        decl.erase(nameStart, colonPos + 2);
    }
    return {std::move(decl), std::move(ns)};
}

inline std::string FormatQualifiedBaseName(asITypeInfo* base, std::string_view ownerNs)
{
    if (base == nullptr)
    {
        return {};
    }

    const char* baseName = base->GetName();
    if (baseName == nullptr || ContainsInternalMarker(baseName))
    {
        return {};
    }

    const char* rawBaseNs = base->GetNamespace();
    const std::string_view baseNs = rawBaseNs != nullptr ? std::string_view(rawBaseNs) : std::string_view();
    if (!baseNs.empty() && baseNs != ownerNs)
    {
        return std::string(baseNs) + "::" + baseName;
    }
    return std::string(baseName);
}

inline void CollectEnums(asIScriptEngine* engine, asUINT start, NamespaceMap& namespaces)
{
    const asUINT enumCount = engine->GetEnumCount();
    for (asUINT i = start; i < enumCount; ++i)
    {
        asITypeInfo* type = engine->GetEnumByIndex(i);
        if (type == nullptr)
        {
            continue;
        }
        const char* name = type->GetName();
        if (name == nullptr || ContainsInternalMarker(name))
        {
            continue;
        }

        EnumDef enumDef;
        enumDef.name = name;

        const asUINT valCount = type->GetEnumValueCount();
        for (asUINT v = 0; v < valCount; ++v)
        {
#if ANGELSCRIPT_VERSION >= 23900
            asINT64 val = 0;
#else
            int val = 0;
#endif
            const char* valName = type->GetEnumValueByIndex(v, &val);
            if (valName == nullptr || ContainsInternalMarker(valName))
            {
                continue;
            }
            enumDef.values.push_back(EnumValue{valName, static_cast<long long>(val)});
        }

        namespaces[SafeNamespace(type->GetNamespace())].enums.push_back(std::move(enumDef));
    }
}

inline void CollectTypedefs(asIScriptEngine* engine,
                            asUINT start,
                            NamespaceMap& namespaces,
                            const DumpOptions& options)
{
    const asUINT typedefCount = engine->GetTypedefCount();
    for (asUINT i = start; i < typedefCount; ++i)
    {
        asITypeInfo* type = engine->GetTypedefByIndex(i);
        if (type == nullptr)
        {
            continue;
        }
        const char* name = type->GetName();
        if (name == nullptr || ContainsInternalMarker(name))
        {
            continue;
        }

#if ANGELSCRIPT_VERSION >= 23900
        const int typeId = type->GetUnderlyingTypeId();
#else
        const int typeId = type->GetTypedefTypeId();
#endif
        const char* underlying = engine->GetTypeDeclaration(typeId, true);
        if (underlying == nullptr || ContainsInternalMarker(underlying))
        {
            continue;
        }

        std::string decl = "typedef " + std::string(underlying) + " " + std::string(name) + ";";
        namespaces[SafeNamespace(type->GetNamespace())].typedefs.push_back(ApplyAlignment(decl, options));
    }
}

inline void CollectFuncdefs(asIScriptEngine* engine,
                            asUINT start,
                            NamespaceMap& namespaces,
                            const DumpOptions& options)
{
    const asUINT funcdefCount = engine->GetFuncdefCount();
    for (asUINT i = start; i < funcdefCount; ++i)
    {
        asITypeInfo* type = engine->GetFuncdefByIndex(i);
        if (type == nullptr)
        {
            continue;
        }
        const char* name = type->GetName();
        if (name != nullptr && ContainsInternalMarker(name))
        {
            continue;
        }
        // Skip template-nested funcdefs (such as array<T>::less) to avoid SDK crashes on unbound subtypes.
        if (type->GetParentType() != nullptr)
        {
            continue;
        }

        asIScriptFunction* sig = type->GetFuncdefSignature();
        if (sig == nullptr)
        {
            continue;
        }
        const char* decl = sig->GetDeclaration(false, true, true);
        if (decl == nullptr || ContainsInternalMarker(decl))
        {
            continue;
        }

        const std::string ns = SafeNamespace(type->GetNamespace());
        std::string declStr = StripNamespacePrefix(std::string(decl), ns);
        if (declStr.rfind("funcdef ", 0) != 0)
        {
            declStr = "funcdef " + declStr;
        }
        namespaces[ns].funcdefs.push_back(EnsureTrailingSemicolon(ApplyAlignment(declStr, options)));
    }
}

inline std::string BuildClassHeader(asITypeInfo* type, std::string_view name)
{
    std::string className(name);
    if (className == "array")
    {
        className = "array<class T>";
    }
    else if (className == "grid")
    {
        className = "grid<class T>";
    }

    const char* rawTypeNs = type->GetNamespace();
    const std::string_view typeNs = rawTypeNs != nullptr ? std::string_view(rawTypeNs) : std::string_view();

    std::vector<std::string> bases;
    if (std::string baseName = FormatQualifiedBaseName(type->GetBaseType(), typeNs); !baseName.empty())
    {
        bases.push_back(std::move(baseName));
    }

    const asUINT ifaceCount = type->GetInterfaceCount();
    for (asUINT j = 0; j < ifaceCount; ++j)
    {
        if (std::string ifaceName = FormatQualifiedBaseName(type->GetInterface(j), typeNs); !ifaceName.empty())
        {
            bases.push_back(std::move(ifaceName));
        }
    }

    std::string header = "class " + className;
    if (!bases.empty())
    {
        header += " : ";
        for (std::size_t k = 0; k < bases.size(); ++k)
        {
            if (k > 0)
            {
                header += ", ";
            }
            header += bases[k];
        }
    }
    return header;
}

inline void CollectClassProperties(asITypeInfo* type,
                                   std::vector<std::string>& properties,
                                   const DumpOptions& options)
{
    const asUINT propCount = type->GetPropertyCount();
    for (asUINT p = 0; p < propCount; ++p)
    {
        const char* propDecl = type->GetPropertyDeclaration(p, false);
        if (propDecl == nullptr || ContainsInternalMarker(propDecl))
        {
            continue;
        }
        properties.push_back(EnsureTrailingSemicolon(ApplyAlignment(propDecl, options)));
    }
}

inline void CollectClassBehaviours(asITypeInfo* type,
                                   std::vector<std::string>& methods,
                                   const DumpOptions& options)
{
    const asUINT behaviourCount = type->GetBehaviourCount();
    for (asUINT b = 0; b < behaviourCount; ++b)
    {
        asEBehaviours behaviour = asBEHAVE_CONSTRUCT;
        asIScriptFunction* fn = type->GetBehaviourByIndex(b, &behaviour);
        if (fn == nullptr)
        {
            continue;
        }
        if (behaviour != asBEHAVE_CONSTRUCT && behaviour != asBEHAVE_DESTRUCT && behaviour != asBEHAVE_FACTORY)
        {
            continue;
        }

        const char* behaviourDecl = fn->GetDeclaration(false, false, true);
        if (behaviourDecl == nullptr || ContainsInternalMarker(behaviourDecl))
        {
            continue;
        }
        methods.push_back(EnsureTrailingSemicolon(ApplyAlignment(behaviourDecl, options)));
    }
}

inline void CollectClassMethods(asITypeInfo* type,
                                std::vector<std::string>& methods,
                                const DumpOptions& options)
{
    const asUINT methodCount = type->GetMethodCount();
    for (asUINT m = 0; m < methodCount; ++m)
    {
        asIScriptFunction* method = type->GetMethodByIndex(m, true);
        if (method == nullptr)
        {
            continue;
        }
        const char* methodDecl = method->GetDeclaration(false, false, true);
        if (methodDecl == nullptr || ContainsInternalMarker(methodDecl))
        {
            continue;
        }
        methods.push_back(EnsureTrailingSemicolon(ApplyAlignment(methodDecl, options)));
    }
}

inline void CollectObjectTypes(asIScriptEngine* engine,
                               asUINT start,
                               NamespaceMap& namespaces,
                               const DumpOptions& options)
{
    const asUINT objCount = engine->GetObjectTypeCount();
    for (asUINT i = start; i < objCount; ++i)
    {
        asITypeInfo* type = engine->GetObjectTypeByIndex(i);
        if (type == nullptr)
        {
            continue;
        }
        const char* name = type->GetName();
        if (name == nullptr || ContainsInternalMarker(name))
        {
            continue;
        }

        ClassDef classDef;
        classDef.header = BuildClassHeader(type, name);
        CollectClassProperties(type, classDef.properties, options);
        CollectClassBehaviours(type, classDef.methods, options);
        CollectClassMethods(type, classDef.methods, options);

        namespaces[SafeNamespace(type->GetNamespace())].classes.push_back(std::move(classDef));
    }
}

inline void CollectGlobalProperties(asIScriptEngine* engine,
                                    asUINT start,
                                    NamespaceMap& namespaces,
                                    const DumpOptions& options)
{
    const asUINT globalPropCount = engine->GetGlobalPropertyCount();
    for (asUINT i = start; i < globalPropCount; ++i)
    {
        const char* propName = nullptr;
        const char* propNs = nullptr;
        int typeId = 0;
        bool isConst = false;
        const int r =
            engine->GetGlobalPropertyByIndex(i, &propName, &propNs, &typeId, &isConst, nullptr, nullptr, nullptr);
        if (r < 0 || propName == nullptr || ContainsInternalMarker(propName))
        {
            continue;
        }

        const char* typeDecl = engine->GetTypeDeclaration(typeId, true);
        if (typeDecl == nullptr || ContainsInternalMarker(typeDecl))
        {
            continue;
        }

        std::string decl = (isConst ? "const " : "") + std::string(typeDecl) + " " + std::string(propName) + ";";
        namespaces[SafeNamespace(propNs)].properties.push_back(ApplyAlignment(decl, options));
    }
}

inline void CollectGlobalFunctions(asIScriptEngine* engine,
                                   asUINT start,
                                   NamespaceMap& namespaces,
                                   const DumpOptions& options)
{
    const asUINT globalFuncCount = engine->GetGlobalFunctionCount();
    for (asUINT i = start; i < globalFuncCount; ++i)
    {
        asIScriptFunction* func = engine->GetGlobalFunctionByIndex(i);
        if (func == nullptr)
        {
            continue;
        }
        const char* decl = func->GetDeclaration(false, true, true);
        if (decl == nullptr || ContainsInternalMarker(decl))
        {
            continue;
        }

        auto [declStr, ns] = SplitNamespaceFromDecl(std::string(decl));
        namespaces[ns].functions.push_back(EnsureTrailingSemicolon(ApplyAlignment(declStr, options)));
    }
}

inline void AppendSignedValue(std::string& out, long long value)
{
    char buffer[32] = {};
    const auto [ptr, ec] = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (ec == std::errc{})
    {
        out.append(buffer, static_cast<std::size_t>(ptr - buffer));
    }
}

inline std::string MakeIndentUnit(const DumpOptions& options)
{
    if (options.useTab)
    {
        return "\t";
    }
    const unsigned width = (options.indentWidth == 0) ? 4u : options.indentWidth;
    return std::string(width, ' ');
}

inline void AppendOpenBrace(std::string& out, std::string_view indent, const DumpOptions& options)
{
    if (options.braceOnNewLine)
    {
        out.push_back('\n');
        out.append(indent);
        out.append("{\n");
    }
    else
    {
        out.append(" {\n");
    }
}

inline void AppendIndentedLines(std::string& out,
                                std::string_view indent,
                                const std::vector<std::string>& lines,
                                const DumpOptions& options,
                                bool isLastInStub = false)
{
    if (lines.empty())
    {
        return;
    }
    for (const std::string& line : lines)
    {
        out.append(indent);
        out.append(line);
        out.push_back('\n');
    }
    if (options.trailingBlankLine || !isLastInStub)
    {
        out.push_back('\n');
    }
}

inline void EmitEnums(std::string& out,
                      std::string_view indent,
                      std::string_view innerIndent,
                      const std::vector<EnumDef>& enums,
                      const DumpOptions& options,
                      bool isLastInStub = false)
{
    for (std::size_t idx = 0; idx < enums.size(); ++idx)
    {
        const EnumDef& enm = enums[idx];
        out.append(indent);
        out.append("enum ");
        out.append(enm.name);
        AppendOpenBrace(out, indent, options);
        for (const EnumValue& val : enm.values)
        {
            out.append(innerIndent);
            out.append(val.name);
            out.append(" = ");
            AppendSignedValue(out, val.value);
            out.append(",\n");
        }
        out.append(indent);
        out.append("}\n");
        if (options.trailingBlankLine || !isLastInStub || idx + 1 < enums.size())
        {
            out.push_back('\n');
        }
    }
}

inline void EmitClasses(std::string& out,
                        std::string_view indent,
                        std::string_view innerIndent,
                        const std::vector<ClassDef>& classes,
                        const DumpOptions& options,
                        bool isLastInStub = false)
{
    for (std::size_t idx = 0; idx < classes.size(); ++idx)
    {
        const ClassDef& cls = classes[idx];
        out.append(indent);
        out.append(cls.header);
        AppendOpenBrace(out, indent, options);
        for (const std::string& prop : cls.properties)
        {
            out.append(innerIndent);
            out.append(prop);
            out.push_back('\n');
        }
        for (const std::string& method : cls.methods)
        {
            out.append(innerIndent);
            out.append(method);
            out.push_back('\n');
        }
        out.append(indent);
        out.append("}\n");
        if (options.trailingBlankLine || !isLastInStub || idx + 1 < classes.size())
        {
            out.push_back('\n');
        }
    }
}

inline bool IsNamespaceEmpty(const NamespaceContent& content) noexcept
{
    return content.enums.empty() && content.typedefs.empty() && content.funcdefs.empty() &&
           content.classes.empty() && content.properties.empty() && content.functions.empty();
}

inline void EmitNamespaceContent(std::string& out,
                                 const std::string& ns,
                                 const NamespaceContent& content,
                                 const DumpOptions& options,
                                 bool isLastNamespace = true)
{
    if (IsNamespaceEmpty(content))
    {
        return;
    }

    const bool isGlobal = ns.empty();
    const std::string unit = MakeIndentUnit(options);
    const std::string indent = isGlobal ? std::string() : unit;
    const std::string innerIndent = isGlobal ? unit : unit + unit;

    if (!isGlobal)
    {
        out.append("namespace ");
        out.append(ns);
        AppendOpenBrace(out, "", options);
    }

    enum class Section
    {
        Enums,
        Typedefs,
        Funcdefs,
        Classes,
        Properties,
        Functions
    };

    Section lastSection = Section::Enums;
    if (!content.functions.empty())
    {
        lastSection = Section::Functions;
    }
    else if (!content.properties.empty())
    {
        lastSection = Section::Properties;
    }
    else if (!content.classes.empty())
    {
        lastSection = Section::Classes;
    }
    else if (!content.funcdefs.empty())
    {
        lastSection = Section::Funcdefs;
    }
    else if (!content.typedefs.empty())
    {
        lastSection = Section::Typedefs;
    }

    const bool trimGlobalTail = isGlobal && isLastNamespace;
    EmitEnums(out, indent, innerIndent, content.enums, options, trimGlobalTail && lastSection == Section::Enums);
    AppendIndentedLines(out, indent, content.typedefs, options, trimGlobalTail && lastSection == Section::Typedefs);
    AppendIndentedLines(out, indent, content.funcdefs, options, trimGlobalTail && lastSection == Section::Funcdefs);
    EmitClasses(out, indent, innerIndent, content.classes, options, trimGlobalTail && lastSection == Section::Classes);
    AppendIndentedLines(
        out, indent, content.properties, options, trimGlobalTail && lastSection == Section::Properties);
    AppendIndentedLines(
        out, indent, content.functions, options, trimGlobalTail && lastSection == Section::Functions);

    if (!isGlobal)
    {
        out.append(options.trailingBlankLine || !isLastNamespace ? "}\n\n" : "}\n");
    }
}

inline std::string BuildStub(asIScriptEngine* engine, const Baseline& baseline, const DumpOptions& options)
{
    NamespaceMap namespaces;
    CollectEnums(engine, baseline.enums, namespaces);
    CollectTypedefs(engine, baseline.typedefs, namespaces, options);
    CollectFuncdefs(engine, baseline.funcdefs, namespaces, options);
    CollectObjectTypes(engine, baseline.objectTypes, namespaces, options);
    CollectGlobalProperties(engine, baseline.globalProperties, namespaces, options);
    CollectGlobalFunctions(engine, baseline.globalFunctions, namespaces, options);

    const std::string* lastNonEmptyNs = nullptr;
    for (const auto& [ns, content] : namespaces)
    {
        if (!IsNamespaceEmpty(content))
        {
            lastNonEmptyNs = &ns;
        }
    }

    std::string out =
        "// This file was generated by angelscript --dump-predefined.\n"
        "//\n"
        "// It represents the AngelScript engine's own registration table dumped directly from the\n"
        "// runtime, rather than an approximate or hand-written description of it. It reflects every\n"
        "// type, property, method, and function that the engine has actually registered.\n"
        "// Editing it by hand defeats the point: any manual changes will diverge from what the engine\n"
        "// really accepts, and will be overwritten whenever the registry is regenerated.\n";
    out.append((lastNonEmptyNs != nullptr || options.trailingBlankLine) ? "\n" : "");

    for (const auto& [ns, content] : namespaces)
    {
        const bool isLastNamespace = (lastNonEmptyNs != nullptr && &ns == lastNonEmptyNs);
        EmitNamespaceContent(out, ns, content, options, isLastNamespace);
    }

    return out;
}

} // namespace detail

/**
 * @brief Walks everything registered in an AngelScript engine and writes a `.as.predefined` stub to a FILE stream.
 * @param[in] engine Initialized AngelScript engine to inspect. Does nothing when nullptr.
 * @param[in,out] out Open C FILE stream receiving the generated stub. Does nothing when nullptr.
 * @param[in] baseline Entry counts to skip for each kind so only later registrations are emitted.
 * @param[in] options Layout options controlling indentation, braces, trailing blank line, and `&`/`@` alignment.
 */
inline void Dump(asIScriptEngine* engine,
                 std::FILE* out,
                 const Baseline& baseline,
                 const DumpOptions& options) noexcept
{
    if (engine == nullptr || out == nullptr)
    {
        return;
    }
    try
    {
        const std::string stub = detail::BuildStub(engine, baseline, options);
        if (!stub.empty())
        {
            std::fwrite(stub.data(), 1, stub.size(), out);
        }
    }
    catch (...)
    {
        return;
    }
}

/**
 * @brief Walks everything registered in an AngelScript engine and writes a `.as.predefined` stub to a FILE stream.
 * @param[in] engine Initialized AngelScript engine to inspect. Does nothing when nullptr.
 * @param[in,out] out Open C FILE stream receiving the generated stub. Does nothing when nullptr.
 * @param[in] baseline Entry counts to skip for each kind so only later registrations are emitted.
 */
inline void Dump(asIScriptEngine* engine, std::FILE* out, const Baseline& baseline = {}) noexcept
{
    Dump(engine, out, baseline, DumpOptions{});
}

/**
 * @brief Walks everything registered in an AngelScript engine and writes a `.as.predefined` stub to an ostream.
 * @param[in] engine Initialized AngelScript engine to inspect. Does nothing when nullptr.
 * @param[in,out] out Output stream receiving the generated stub. Does nothing when the stream is in an error state.
 * @param[in] baseline Entry counts to skip for each kind so only later registrations are emitted.
 * @param[in] options Layout options controlling indentation, braces, trailing blank line, and `&`/`@` alignment.
 */
inline void Dump(asIScriptEngine* engine,
                 std::ostream& out,
                 const Baseline& baseline,
                 const DumpOptions& options) noexcept
{
    if (engine == nullptr || !out)
    {
        return;
    }
    try
    {
        const std::string stub = detail::BuildStub(engine, baseline, options);
        if (!stub.empty())
        {
            out.write(stub.data(), static_cast<std::streamsize>(stub.size()));
        }
    }
    catch (...)
    {
        return;
    }
}

/**
 * @brief Walks everything registered in an AngelScript engine and writes a `.as.predefined` stub to an ostream.
 * @param[in] engine Initialized AngelScript engine to inspect. Does nothing when nullptr.
 * @param[in,out] out Output stream receiving the generated stub. Does nothing when the stream is in an error state.
 * @param[in] baseline Entry counts to skip for each kind so only later registrations are emitted.
 */
inline void Dump(asIScriptEngine* engine, std::ostream& out, const Baseline& baseline = {}) noexcept
{
    Dump(engine, out, baseline, DumpOptions{});
}

} // namespace as_api_dumper
