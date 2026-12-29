function Get-Placeholders([string]$value) {
    $indexed = [regex]::Matches($value, "(?<!\{)\{\d+(?:[^}]*)?\}(?!\})") | ForEach-Object Value
    $printf = [regex]::Matches(
        $value.Replace("%%", ""),
        "%[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|j|z|t|L|I32|I64)?[diuoxXfFeEgGaAcspn]") | ForEach-Object Value
    return @(($indexed + $printf) | Sort-Object)
}
