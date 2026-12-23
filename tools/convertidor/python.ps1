# Python 3.12.10 (paquete oficial de nuget.org) en work/herramientas/python, comprobado con su SHA-512. Lo llama CONVERTIR.bat.
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'
$h = 'u9pNz2iKlCEbYtUJaKkbOPMF0LjR7NkCafdKhvigpPzrt8oWKgdTpHaR6z3wyWQAm9PYGUxv0Zr66NX9AeHMDw=='
$d = 'work/herramientas'; $z = "$d/bajadas/python.3.12.10.zip"
try {
  New-Item -ItemType Directory -Force "$d/bajadas" | Out-Null
  if (-not (Test-Path $z)) {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -UseBasicParsing 'https://api.nuget.org/v3-flatcontainer/python/3.12.10/python.3.12.10.nupkg' -OutFile $z
  }
  $f = [IO.File]::ReadAllBytes((Resolve-Path $z)); $x = [Convert]::ToBase64String([Security.Cryptography.SHA512]::Create().ComputeHash($f))
  if ($x -ne $h) { Remove-Item $z; throw 'El archivo de Python no es el esperado (su huella no coincide). No se ha usado.' }
  Expand-Archive $z "$d/python" -Force
} catch { Write-Host "ERROR: $_"; exit 1 }
