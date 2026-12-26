// <copyright file="JsonObjectDeserializer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Json;

using System.IO;
using System.Runtime.CompilerServices;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;

/// <summary>
/// A json deserializer which is able to resolve circular references.
/// </summary>
public class JsonObjectDeserializer
{
    private static readonly Type[] IgnoredTypes = { typeof(ConstantElement) };

    private static readonly ReferenceResolvingConverterFactory ReferenceConverterFactory = new()
    {
        IgnoredTypes = IgnoredTypes,
    };

    private readonly ConditionalWeakTable<ReferenceHandler, JsonSerializerOptions> _optionsCache = new();

    /// <summary>
    /// Deserializes the json string to an object of <typeparamref name="T" />.
    /// </summary>
    /// <typeparam name="T">The type of an object to which the json string should be serialized to.</typeparam>
    /// <param name="textReader">The text reader with the json result string.</param>
    /// <param name="referenceHandler">The reference resolver.</param>
    /// <returns>
    /// The resulting object which has been deserialized from the <paramref name="textReader" />.
    /// </returns>
    public T? Deserialize<T>(Stream textReader, ReferenceHandler referenceHandler)
    {
        var options = this.GetOptions(referenceHandler);
        using var scope = (referenceHandler as IIdReferenceHandler)?.BeginScope();
        return JsonSerializer.Deserialize<T>(textReader, options);
    }

    /// <summary>
    /// Asynchronously deserializes the json stream to an object of <typeparamref name="T" />.
    /// </summary>
    /// <typeparam name="T">The type of an object to which the json stream should be deserialized to.</typeparam>
    /// <param name="textReader">The stream with the json result.</param>
    /// <param name="referenceHandler">The reference resolver.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>
    /// The resulting object which has been deserialized from the <paramref name="textReader" />.
    /// </returns>
    public async ValueTask<T?> DeserializeAsync<T>(
        Stream textReader,
        ReferenceHandler referenceHandler,
        CancellationToken cancellationToken = default)
    {
        var options = this.GetOptions(referenceHandler);
        using var scope = (referenceHandler as IIdReferenceHandler)?.BeginScope();
        return await JsonSerializer.DeserializeAsync<T>(textReader, options, cancellationToken).ConfigureAwait(false);
    }

    /// <summary>
    /// Called before the deserialization happens. Can be overwritten to apply additional settings.
    /// </summary>
    /// <param name="options">The serializer options.</param>
    protected virtual void BeforeDeserialize(JsonSerializerOptions options)
    {
        // can be overwritten to apply additional settings.
    }

    private JsonSerializerOptions GetOptions(ReferenceHandler referenceHandler)
    {
        ArgumentNullException.ThrowIfNull(referenceHandler);
        if (this._optionsCache.TryGetValue(referenceHandler, out var options))
        {
            return options;
        }

        return this._optionsCache.GetValue(referenceHandler, this.CreateOptions);
    }

    private JsonSerializerOptions CreateOptions(ReferenceHandler referenceHandler)
    {
        var options = new JsonSerializerOptions
        {
            ReferenceHandler = referenceHandler,
            Converters = { ReferenceConverterFactory },
        };

        this.BeforeDeserialize(options);
        return options;
    }
}