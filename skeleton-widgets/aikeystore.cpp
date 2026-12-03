#include "aikeystore.h"

#include <windows.h>
#include <wincred.h>

namespace {

constexpr wchar_t kTarget[] = L"DunDun/DeepSeekApiKey";

} // namespace

namespace AiKeyStore {

bool save(const QString &key)
{
    if (key.isEmpty()) return clear();
    const QByteArray utf8 = key.toUtf8();
    CREDENTIALW cred{};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<LPWSTR>(kTarget);
    cred.CredentialBlobSize = static_cast<DWORD>(utf8.size());
    cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char *>(utf8.constData()));
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    cred.UserName = const_cast<LPWSTR>(L"DunDun");
    return CredWriteW(&cred, 0) == TRUE;
}

bool load(QString *key)
{
    if (!key) return false;
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(kTarget, CRED_TYPE_GENERIC, 0, &cred) || !cred) return false;
    const QByteArray utf8(reinterpret_cast<const char *>(cred->CredentialBlob),
                          static_cast<int>(cred->CredentialBlobSize));
    *key = QString::fromUtf8(utf8);
    CredFree(cred);
    return true;
}

bool clear()
{
    if (CredDeleteW(kTarget, CRED_TYPE_GENERIC, 0)) return true;
    return GetLastError() == ERROR_NOT_FOUND;
}

} // namespace AiKeyStore
