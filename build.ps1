$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    $flags = @('-std=c++17','-O2','-Wall','-Wextra','-Werror','-static','-s','-Wl,--no-insert-timestamp')
    & g++ @flags tests.cpp -o build/tests.exe
    if ($LASTEXITCODE) { throw 'Tests did not compile' }
    & .\build\tests.exe
    if ($LASTEXITCODE) { throw 'Tests failed' }
    & g++ @flags -shared plugin.cpp -o build/CompanionArms.asi
    if ($LASTEXITCODE) { throw 'Plugin did not compile' }
    Copy-Item -LiteralPath CompanionArms.ini,README.md,THIRD_PARTY.md -Destination build -Force
    Compress-Archive -LiteralPath build/CompanionArms.asi,build/CompanionArms.ini,build/README.md,build/THIRD_PARTY.md -DestinationPath build/CompanionArms-0.1.2-win64.zip -Force
    Get-FileHash -LiteralPath build/CompanionArms.asi,build/CompanionArms-0.1.2-win64.zip
} finally {
    Pop-Location
}
