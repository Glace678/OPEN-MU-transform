// <copyright file="IGraphElement.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 内建图节点可在对外通知之外声明依赖边；第三方 IElement 仍使用原事件。
namespace MUnique.OpenMU.AttributeSystem;

internal interface IGraphElement
{
    ChangeNode Changes { get; }
}
