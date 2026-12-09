// Read-only GL / RHI capabilities exported to the application log on request.
#pragma once

class CErrorReport;
namespace Render::Diagnostics
{
void WriteGraphics(CErrorReport& report);
}
