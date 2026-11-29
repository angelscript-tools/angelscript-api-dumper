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

inline void CollectTypedefs(asIScriptEngine* engine, asUINT start, NamespaceMap& namespaces)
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
        namespaces[SafeNamespace(type->GetNamespace())].typedefs.push_back(std::move(decl));
    }
}

inline void CollectFuncdefs(asIScriptEngine* engine, asUINT start, NamespaceMap& namespaces)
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
        namespaces[ns].funcdefs.push_back(EnsureTrailingSemicolon(std::move(declStr)));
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

inline void CollectClassProperties(asITypeInfo* type, std::vector<std::string>& properties)
{
    const asUINT propCount = type->GetPropertyCount();
    for (asUINT p = 0; p < propCount; ++p)
    {
        const char* propDecl = type->GetPropertyDeclaration(p, false);
        if (propDecl == nullptr || ContainsInternalMarker(propDecl))
        {
            continue;
        }
        properties.push_back(EnsureTrailingSemicolon(std::string(propDecl)));
    }
}

inline void CollectClassBehaviours(asITypeInfo* type, std::vector<std::string>& methods)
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
        methods.push_back(EnsureTrailingSemicolon(std::string(behaviourDecl)));
    }
}

inline void CollectClassMethods(asITypeInfo* type, std::vector<std::string>& methods)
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
        methods.push_back(EnsureTrailingSemicolon(std::string(methodDecl)));
    }
}

inline void CollectObjectTypes(asIScriptEngine* engine, asUINT start, NamespaceMap& namespaces)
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
        CollectClassProperties(type, classDef.properties);
        CollectClassBehaviours(type, classDef.methods);
        CollectClassMethods(type, classDef.methods);

        namespaces[SafeNamespace(type->GetNamespace())].classes.push_back(std::move(classDef));
    }
}

inline void CollectGlobalProperties(asIScriptEngine* engine, asUINT start, NamespaceMap& namespaces)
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
        namespaces[SafeNamespace(propNs)].properties.push_back(std::move(decl));
    }
}

inline void CollectGlobalFunctions(asIScriptEngine* engine, asUINT start, NamespaceMap& namespaces)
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
        namespaces[ns].functions.push_back(EnsureTrailingSemicolon(std::move(declStr)));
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

inline void AppendIndentedLines(std::string& out, std::string_view indent, const std::vector<std::string>& lines)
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
    out.push_back('\n');
}

inline void EmitEnums(std::string& out,
                      std::string_view indent,
                      std::string_view innerIndent,
                      const std::vector<EnumDef>& enums)
{
    for (const EnumDef& enm : enums)
    {
        out.append(indent);
        out.append("enum ");
        out.append(enm.name);
        out.push_back('\n');
        out.append(indent);
        out.append("{\n");
        for (const EnumValue& val : enm.values)
        {
            out.append(innerIndent);
            out.append(val.name);
            out.append(" = ");
            AppendSignedValue(out, val.value);
            out.append(",\n");
        }
        out.append(indent);
        out.append("}\n\n");
    }
}

inline void EmitClasses(std::string& out,
                        std::string_view indent,
                        std::string_view innerIndent,
                        const std::vector<ClassDef>& classes)
{
    for (const ClassDef& cls : classes)
    {
        out.append(indent);
        out.append(cls.header);
        out.push_back('\n');
        out.append(indent);
        out.append("{\n");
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
        out.append("}\n\n");
    }
}

inline void EmitNamespaceContent(std::string& out, const std::string& ns, const NamespaceContent& content)
{
    const bool isEmpty = content.enums.empty() && content.typedefs.empty() && content.funcdefs.empty() &&
                         content.classes.empty() && content.properties.empty() && content.functions.empty();
    if (isEmpty)
    {
        return;
    }

    const bool isGlobal = ns.empty();
    const std::string_view indent = isGlobal ? "" : "    ";
    const std::string_view innerIndent = isGlobal ? "    " : "        ";

    if (!isGlobal)
    {
        out.append("namespace ");
        out.append(ns);
        out.append("\n{\n");
    }

    EmitEnums(out, indent, innerIndent, content.enums);
    AppendIndentedLines(out, indent, content.typedefs);
    AppendIndentedLines(out, indent, content.funcdefs);
    EmitClasses(out, indent, innerIndent, content.classes);
    AppendIndentedLines(out, indent, content.properties);
    AppendIndentedLines(out, indent, content.functions);

    if (!isGlobal)
    {
        out.append("}\n\n");
    }
}

inline std::string BuildStub(asIScriptEngine* engine, const Baseline& baseline)
{
    NamespaceMap namespaces;
    CollectEnums(engine, baseline.enums, namespaces);
    CollectTypedefs(engine, baseline.typedefs, namespaces);
    CollectFuncdefs(engine, baseline.funcdefs, namespaces);
    CollectObjectTypes(engine, baseline.objectTypes, namespaces);
    CollectGlobalProperties(engine, baseline.globalProperties, namespaces);
    CollectGlobalFunctions(engine, baseline.globalFunctions, namespaces);

    std::string out =
        "// This file was generated by angelscript --dump-predefined.\n"
        "//\n"
        "// It represents the AngelScript engine's own registration table dumped directly from the\n"
        "// runtime, rather than an approximate or hand-written description of it. It reflects every\n"
        "// type, property, method, and function that the engine has actually registered.\n"
        "// Editing it by hand defeats the point: any manual changes will diverge from what the engine\n"
        "// really accepts, and will be overwritten whenever the registry is regenerated.\n\n";

    for (const auto& [ns, content] : namespaces)
    {
        EmitNamespaceContent(out, ns, content);
    }

    return out;
}

} // namespace detail

/**
 * @brief Walks everything registered in an AngelScript engine and writes a `.as.predefined` stub to a FILE stream.
 * @param[in] engine Initialized AngelScript engine to inspect. Does nothing when nullptr.
 * @param[in,out] out Open C FILE stream receiving the generated stub. Does nothing when nullptr.
 * @param[in] baseline Entry counts to skip for each kind so only later registrations are emitted.
 */
inline void Dump(asIScriptEngine* engine, std::FILE* out, const Baseline& baseline = {}) noexcept
{
    if (engine == nullptr || out == nullptr)
    {
        return;
    }
    try
    {
        const std::string stub = detail::BuildStub(engine, baseline);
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
 * @brief Walks everything registered in an AngelScript engine and writes a `.as.predefined` stub to an ostream.
 * @param[in] engine Initialized AngelScript engine to inspect. Does nothing when nullptr.
 * @param[in,out] out Output stream receiving the generated stub. Does nothing when the stream is in an error state.
 * @param[in] baseline Entry counts to skip for each kind so only later registrations are emitted.
 */
inline void Dump(asIScriptEngine* engine, std::ostream& out, const Baseline& baseline = {}) noexcept
{
    if (engine == nullptr || !out)
    {
        return;
    }
    try
    {
        const std::string stub = detail::BuildStub(engine, baseline);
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

} // namespace as_api_dumper
