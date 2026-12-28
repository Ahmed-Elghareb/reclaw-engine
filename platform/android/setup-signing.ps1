$ErrorActionPreference = 'Stop'
$repo = 'eHerbaciarz/reclaw-engine'
$folder = Join-Path $HOME '.reclaw-signing'
$file = Join-Path $folder 'reclaw-release.jks'
$names = gh secret list --repo $repo --limit 1000 --json name --jq '.[].name'
if ($LASTEXITCODE) { throw 'Check gh auth login and repository secret permissions.' }
if ($names -contains 'RECLAW_ANDROID_JKS') { throw 'Signing key already configured. Never replace it automatically.' }
if (($names -contains 'RECLAW_ANDROID_PASSWORD') -and !(Test-Path -LiteralPath $file)) { throw 'Restore the existing keystore first.' }
New-Item -ItemType Directory -Force -Path $folder | Out-Null
$secure = Read-Host 'Enter a strong keystore password saved in your password manager (at least 16 characters)' -AsSecureString
if ($secure.Length -lt 16) { throw 'Password too short.' }
try {
    $env:RECLAW_SETUP_PASS = [System.Net.NetworkCredential]::new('', $secure).Password
    if ($env:RECLAW_SETUP_PASS -match '[^!-~]') { throw 'Use printable ASCII without spaces.' }
    if (!(Test-Path -LiteralPath $file)) {
        keytool -genkeypair -keystore $file -storetype JKS -alias reclaw -keyalg RSA -keysize 3072 -validity 15000 -dname 'CN=ReClaw' -storepass:env RECLAW_SETUP_PASS -keypass:env RECLAW_SETUP_PASS
        if ($LASTEXITCODE) { throw 'Cannot generate key.' }
    }
    keytool -list -keystore $file -alias reclaw -storepass:env RECLAW_SETUP_PASS
    if ($LASTEXITCODE) { throw 'Check the keystore password.' }
    $env:RECLAW_SETUP_PASS | gh secret set RECLAW_ANDROID_PASSWORD --repo $repo
    if ($LASTEXITCODE) { throw 'Password upload failed.' }
    [Convert]::ToBase64String([IO.File]::ReadAllBytes($file)) | gh secret set RECLAW_ANDROID_JKS --repo $repo
    if ($LASTEXITCODE) { throw 'Key upload failed. Retry with the same password.' }
    Write-Host "Signing configured. Back up $file and keep the password separately."
} finally {
    Remove-Item Env:RECLAW_SETUP_PASS -ErrorAction SilentlyContinue
    $secure.Dispose()
}
