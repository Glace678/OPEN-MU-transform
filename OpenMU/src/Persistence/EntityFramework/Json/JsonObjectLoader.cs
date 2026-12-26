// <copyright file="JsonObjectLoader.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework.Json;

using System.Collections.Concurrent;
using System.Data;
using System.IO;
using System.Text.Json.Serialization;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Metadata;
using MUnique.OpenMU.Persistence.Json;

/// <summary>
/// A class which allows to load objects from the database by using a query provided by the <see cref="JsonQueryBuilder"/>
/// which retrieves a whole object graph by using json functions of postgres.
/// </summary>
public class JsonObjectLoader
{
    /// <summary>
    /// The statement which disables the JIT compilation of PostgreSQL for the query which follows it in the same command.
    /// </summary>
    /// <remarks>
    /// The json queries consist of hundreds of small correlated sub queries. Their cost estimate is so high,
    /// that PostgreSQL compiles them with LLVM, which took about 7 seconds for the game configuration query,
    /// while the execution itself just takes about half a second. The compiled code isn't cached,
    /// not even for prepared statements, so this happens on every execution.
    /// The statements of one command run in one (implicit) transaction, so the setting is just effective for
    /// the query. When the command runs in an explicit transaction, it's effective until the end of the transaction.
    /// </remarks>
    private const string DisableJitStatement = "SET LOCAL jit = off;";

    /// <summary>
    /// The cache of the built queries. Building a query walks the whole navigation tree of the entity type
    /// and results in a large string, so it is done only once per query builder, CLR entity type and id-flag.
    /// The query shape depends on the model navigations, which are identical across runtime and complete models.
    /// </summary>
    private static readonly ConcurrentDictionary<(Type QueryBuilderType, Type EntityType, bool ById), string> QueryCache = new();

    private readonly JsonQueryBuilder _queryBuilder;
    private readonly JsonObjectDeserializer _deserializer;
    private readonly ReferenceHandler _referenceHandler;

    /// <summary>
    /// Initializes a new instance of the <see cref="JsonObjectLoader" /> class.
    /// </summary>
    /// <param name="queryBuilder">The query builder.</param>
    /// <param name="deserializer">The deserializer.</param>
    /// <param name="referenceHandler">The reference handler.</param>
    public JsonObjectLoader(JsonQueryBuilder queryBuilder, JsonObjectDeserializer deserializer, ReferenceHandler referenceHandler)
    {
        this._queryBuilder = queryBuilder;
        this._deserializer = deserializer;
        this._referenceHandler = referenceHandler;
    }

    /// <summary>
    /// Loads all objects of the specified type <typeparamref name="T"/>.
    /// Please note, that it's expected that the database connection is already established when calling this method.
    /// </summary>
    /// <typeparam name="T">The type of the <see cref="IIdentifiable"/> object.</typeparam>
    /// <param name="context">The context.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>All objects of <typeparamref name="T"/>.</returns>
    public async ValueTask<IEnumerable<T>> LoadAllObjectsAsync<T>(DbContext context, CancellationToken cancellationToken = default)
        where T : class, IIdentifiable
    {
        cancellationToken.ThrowIfCancellationRequested();

        var result = new List<T>();
        var type = context.Model.FindEntityType(typeof(T)) ?? throw new ArgumentException(
            $"{typeof(T)} is not included in the model of the context.");
        var queryString = this.GetQuery(type, false);
        await using var command = context.Database.GetDbConnection().CreateCommand();
        command.CommandText = queryString;
        await using var reader = await command.ExecuteReaderAsync(CommandBehavior.SequentialAccess, cancellationToken)
            .ConfigureAwait(false);
        if (reader.HasRows)
        {
            while (await reader.ReadAsync(cancellationToken).ConfigureAwait(false))
            {
                await using var textReader = reader.GetStream(2);
                cancellationToken.ThrowIfCancellationRequested();
                var item = await this.DeserializeObjectAsync<T>(textReader, cancellationToken).ConfigureAwait(false);
                if (item is not null)
                {
                    result.Add(item);
                }
            }
        }

        return result;
    }

    /// <summary>
    /// Loads the object with the specified id from the context.
    /// Please note, that it's expected that the database connection is already established when calling this method.
    /// </summary>
    /// <typeparam name="T">The type of the <see cref="IIdentifiable"/> object.</typeparam>
    /// <param name="id">The identifier of the object which should be loaded.</param>
    /// <param name="context">The context.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The loaded object, if available; Otherwise, null.</returns>
    public async ValueTask<T?> LoadObjectAsync<T>(Guid id, DbContext context, CancellationToken cancellationToken = default)
        where T : class, IIdentifiable
    {
        cancellationToken.ThrowIfCancellationRequested();

        var key = (this._queryBuilder.GetType(), typeof(T), true);
        if (!QueryCache.TryGetValue(key, out var queryString))
        {
            await using var completeContext = new EntityDataContext();
            var type = completeContext.Model.FindEntityType(typeof(T))
                ?? throw new ArgumentException($"{typeof(T)} is not included in the model of the context.");
            queryString = this.GetQuery(type, true);
        }

        await using var command = context.Database.GetDbConnection().CreateCommand();
        command.CommandText = queryString;
        var idParameter = command.CreateParameter();
        idParameter.ParameterName = "id";
        idParameter.Value = id;

        command.Parameters.Add(idParameter);
        await using var reader = await command.ExecuteReaderAsync(
            CommandBehavior.SequentialAccess | CommandBehavior.SingleResult, cancellationToken).ConfigureAwait(false);
        if (reader.HasRows && await reader.ReadAsync(cancellationToken).ConfigureAwait(false))
        {
            await using var textReader = reader.GetStream(2);
            return await this.DeserializeObjectAsync<T>(textReader, cancellationToken).ConfigureAwait(false);
        }

        return default;
    }

    private async ValueTask<T?> DeserializeObjectAsync<T>(Stream textReader, CancellationToken cancellationToken)
    {
        using var scope = (this._referenceHandler as IIdReferenceHandler)?.BeginScope();
        return await this._deserializer
            .DeserializeAsync<T>(textReader, this._referenceHandler, cancellationToken)
            .ConfigureAwait(false);
    }

    private string GetQuery(IEntityType type, bool byId)
    {
        var key = (this._queryBuilder.GetType(), type.ClrType, byId);
        return QueryCache.GetOrAdd(
            key,
            static (k, state) =>
            {
                var entityQuery = state.QueryBuilder.BuildJsonQueryForEntity(state.EntityType);
                var query = DisableJitStatement + Environment.NewLine + entityQuery;
                return k.ById ? query + " where result.\"Id\" = @id;" : query;
            },
            (QueryBuilder: this._queryBuilder, EntityType: type));
    }
}