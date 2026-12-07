// <copyright file="PlugInProxyTypeGenerator.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.PlugIns;

using System.ComponentModel;
using System.Reflection;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using static Microsoft.CodeAnalysis.CSharp.SyntaxFactory;

/// <summary>
/// Generates the implementations of <see cref="IPlugInContainer{TPlugIn}"/> for specific plugin interface types.
/// </summary>
internal class PlugInProxyTypeGenerator
{
    /// <summary>
    /// Generates the proxy for the given <typeparamref name="TPlugIn"/> interface.
    /// </summary>
    /// <typeparam name="TPlugIn">The type of the plug in.</typeparam>
    /// <param name="manager">The manager.</param>
    /// <returns>The generated proxy implementation.</returns>
    /// <exception cref="ArgumentException">
    /// Generic type argument {typeof(TPlugIn)}
    /// or
    /// Generic type argument {typeof(TPlugIn)} is not marked with {typeof(PlugInPointAttribute)}.
    /// </exception>
    /// <exception cref="T:System.Reflection.AmbiguousMatchException">More than one of the requested attributes was found.</exception>
    public IPlugInContainer<TPlugIn> GenerateProxy<TPlugIn>(PlugInManager manager)
    {
        var type = typeof(TPlugIn);
        if (!type.IsInterface)
        {
            throw new ArgumentException($"Generic type argument {typeof(TPlugIn)} is not an interface.");
        }

        var attribute = type.GetCustomAttribute<PlugInPointAttribute>();
        if (attribute is null)
        {
            throw new ArgumentException($"Generic type argument {typeof(TPlugIn)} is not marked with {typeof(PlugInPointAttribute)}.");
        }

        var syntaxFactory = CompilationUnit();
        var namespaceSyntax = NamespaceDeclaration(ParseName(this.GetType().Namespace + ".Proxies"))
            .AddUsings(
                UsingDirective(ParseName("System")),
                UsingDirective(ParseName("System.Threading.Tasks")),
                UsingDirective(ParseName(typeof(TPlugIn).Namespace!)));
        var referencedNamespaces = this.GetReferencedNamespaces(type).Select(ns => UsingDirective(ParseName(ns)));
        namespaceSyntax = namespaceSyntax.AddUsings(referencedNamespaces.ToArray());
        var typeSyntax = this.ImplementProxyType<TPlugIn>(type);

        namespaceSyntax = namespaceSyntax.AddMembers(typeSyntax);
        syntaxFactory = syntaxFactory.AddMembers(namespaceSyntax).NormalizeWhitespace();
        var proxyAssembly = syntaxFactory.SyntaxTree.CompileAndLoad(typeSyntax.Identifier.Text);
        var proxyType = proxyAssembly.GetType(namespaceSyntax.Name + "." + typeSyntax.Identifier.Text)!;
        return (IPlugInContainer<TPlugIn>)Activator.CreateInstance(proxyType, manager)!;
    }

    private static string BuildFastPath(ProxyMethod signature, string failure)
    {
        return $$"""
            try
            {
                for (var index = 0; index < snapshot.Length; index++)
                {
                    {{signature.BreakIfCancelled}}
                    var operation = snapshot.Span[index].{{signature.Invocation}};
                    if (!operation.IsCompletedSuccessfully)
                    {
                        return ResumeAsync(operation, snapshot, index + 1{{signature.ForwardedArguments}});
                    }

                    operation.GetAwaiter().GetResult();
                }
            }
            catch (Exception error)
            {
                return {{failure}};
            }
            """;
    }

    private static string BuildSlowPath(ProxyMethod signature, string resultType, string typeName)
    {
        return $$"""
            static async {{resultType}} ResumeAsync(
                {{resultType}} pending, ReadOnlyMemory<{{typeName}}> snapshot, int index{{signature.MoreParameters}})
            {
                await pending.ConfigureAwait(false);
                for (; index < snapshot.Length; index++)
                {
                    {{signature.BreakIfCancelled}}
                    await snapshot.Span[index].{{signature.Invocation}}.ConfigureAwait(false);
                }
            }
            """;
    }

    private static string PrefixComma(List<string> values)
        => values.Count > 0 ? ", " + string.Join(", ", values) : string.Empty;

    private IEnumerable<string> GetReferencedNamespaces(Type type)
    {
        return type.GetMethods()
            .SelectMany(method => method.GetParameters()
                .SelectMany(p => this.GetNamespaces(p.ParameterType)))
            .Distinct();
    }

    private IEnumerable<string> GetNamespaces(Type type)
    {
        if (type.IsArray)
        {
            foreach (var ns in this.GetNamespaces(type.GetElementType()!))
            {
                yield return ns;
            }
        }
        else
        {
            if (!string.IsNullOrWhiteSpace(type.Namespace))
            {
                yield return type.Namespace;
            }

            if (type.IsGenericType)
            {
                foreach (var arg in type.GetGenericArguments())
                {
                    foreach (var ns in this.GetNamespaces(arg))
                    {
                        yield return ns;
                    }
                }
            }
        }
    }

    private string GetTypeName(Type type)
    {
        if (type.IsGenericType)
        {
            var baseName = type.Name.Split('`')[0];
            var genericArguments = string.Join(", ", type.GetGenericArguments().Select(this.GetTypeName));
            if (type.DeclaringType != null)
            {
                return this.GetTypeName(type.DeclaringType) + "." + baseName + "<" + genericArguments + ">";
            }

            return baseName + "<" + genericArguments + ">";
        }

        if (type.DeclaringType != null)
        {
            return this.GetTypeName(type.DeclaringType) + "." + type.Name;
        }

        return type.Name;
    }

    private ClassDeclarationSyntax ImplementProxyType<TPlugIn>(Type type)
    {
        var typeName = this.GetTypeName(type);
        var proxyTypeName = typeof(TPlugIn).Name.Substring(1) + "Proxy";
        var typeSyntax = ClassDeclaration(proxyTypeName)
            .AddModifiers(Token(SyntaxKind.PublicKeyword))
            .AddBaseListTypes(
                SimpleBaseType(ParseTypeName($"{nameof(PlugInContainerBase<>)}<{typeName}>")),
                SimpleBaseType(ParseTypeName(typeName)));
        typeSyntax = typeSyntax.AddMembers(this.ImplementConstructor(proxyTypeName));
        foreach (var method in type.GetMethods().Where(m => m.ReturnType == typeof(void)))
        {
            MethodDeclarationSyntax methodDeclaration = this.ImplementMethod(method);
            typeSyntax = typeSyntax.AddMembers(methodDeclaration);
        }

        foreach (var method in type.GetMethods().Where(m => m.ReturnType == typeof(ValueTask) || m.ReturnType == typeof(Task)))
        {
            MethodDeclarationSyntax methodDeclaration = this.ImplementAsyncMethod(type, method);
            typeSyntax = typeSyntax.AddMembers(methodDeclaration);
        }

        return typeSyntax;
    }

    private ConstructorDeclarationSyntax ImplementConstructor(string proxyTypeName)
    {
        return ConstructorDeclaration(proxyTypeName)
            .WithModifiers(TokenList(Token(SyntaxKind.PublicKeyword)))
            .WithParameterList(ParameterList(SeparatedList(
                new[]
                {
                    Parameter(
                        List<AttributeListSyntax>(),
                        TokenList(),
                        ParseTypeName(nameof(PlugInManager)),
                        ParseToken("manager"),
                        null),
                })))
            .WithInitializer(
                ConstructorInitializer(SyntaxKind.BaseConstructorInitializer)
                    .AddArgumentListArguments(Argument(IdentifierName("manager"))))
            .WithBody(Block()); // empty body
    }

    private MethodDeclarationSyntax ImplementAsyncMethod(Type type, MethodInfo method)
    {
        var signature = this.DescribeMethod(method);
        var resultType = method.ReturnType.Name;
        var failure = resultType == nameof(ValueTask)
            ? "new ValueTask(PreserveAsyncFailureAsync(error))"
            : "PreserveAsyncFailureAsync(error)";
        var typeName = this.GetTypeName(type);
        return signature.Declaration.WithBody(Block(
            ParseStatement("var snapshot = this.ActivePlugInSnapshot;"),
            ParseStatement(BuildFastPath(signature, failure)),
            ParseStatement($"return {resultType}.CompletedTask;"),
            ParseStatement(BuildSlowPath(signature, resultType, typeName))));
    }

    private MethodDeclarationSyntax ImplementMethod(MethodInfo method)
    {
        var signature = this.DescribeMethod(method);
        return signature.Declaration.WithBody(Block(
            ParseStatement($$"""
                foreach (var plugIn in this.ActivePlugInSnapshot.Span)
                {
                    {{signature.BreakIfCancelled}}
                    plugIn.{{signature.Invocation}};
                }
                """)));
    }

    private ProxyMethod DescribeMethod(MethodInfo method)
    {
        var returnType = method.ReturnType == typeof(void)
            ? (TypeSyntax)PredefinedType(Token(SyntaxKind.VoidKeyword))
            : ParseTypeName(method.ReturnType.Name);
        var declaration = MethodDeclaration(returnType, method.Name).AddModifiers(Token(SyntaxKind.PublicKeyword));
        var arguments = new List<string>();
        var parameters = new List<string>();
        string? cancellation = null;
        foreach (var parameter in method.GetParameters())
        {
            var name = $"argument{parameter.Position}";
            var parameterType = this.GetTypeName(parameter.ParameterType);
            declaration = declaration.AddParameterListParameters(
                Parameter(Identifier(name)).WithType(ParseTypeName(parameterType)));
            arguments.Add(name);
            parameters.Add($"{parameterType} {name}");
            if (typeof(CancelEventArgs).IsAssignableFrom(parameter.ParameterType))
            {
                cancellation ??= $"if ({name}.Cancel) {{ break; }}";
            }
        }

        return new ProxyMethod(
            declaration,
            $"{method.Name}({string.Join(", ", arguments)})",
            PrefixComma(arguments),
            PrefixComma(parameters),
            cancellation ?? string.Empty);
    }

    private sealed record ProxyMethod(
        MethodDeclarationSyntax Declaration,
        string Invocation,
        string ForwardedArguments,
        string MoreParameters,
        string BreakIfCancelled);
}
