// <copyright file="IAttributeCalculation.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 值缓存只负责并发发布；具体节点负责按数学契约计算。
namespace MUnique.OpenMU.AttributeSystem;

internal interface IAttributeCalculation
{
    float Calculate();
}
