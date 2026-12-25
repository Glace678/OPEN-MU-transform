// Lifetime anchor in the application entry module. Registers and unbinds host callbacks.
#pragma once

namespace App::InputDiagnostics
{
struct Binding
{
    Binding();
};

void Unbind();
}
