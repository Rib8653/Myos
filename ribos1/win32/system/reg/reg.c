/* reg.exe: look at and change the registry from the Command Prompt, like
 * Windows' reg command:
 *   reg query  <key> [/v name]
 *   reg add    <key> [/v name] [/t REG_SZ|REG_DWORD|REG_EXPAND_SZ] [/d data]
 *   reg delete <key> [/v name]
 * Keys start with HKLM, HKCU, HKCR, HKU or their long names. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static HKEY root_of(const char *key, const char **rest)
{
    static const struct { const char *s, *l; HKEY h; } roots[] = {
        { "HKLM", "HKEY_LOCAL_MACHINE", HKEY_LOCAL_MACHINE }, { "HKCU", "HKEY_CURRENT_USER", HKEY_CURRENT_USER },
        { "HKCR", "HKEY_CLASSES_ROOT", HKEY_CLASSES_ROOT },   { "HKU", "HKEY_USERS", HKEY_USERS },
        { "HKCC", "HKEY_CURRENT_CONFIG", HKEY_CURRENT_CONFIG },
    };
    for (unsigned i = 0; i < sizeof roots / sizeof roots[0]; i++) {
        const char *names[2] = { roots[i].s, roots[i].l };
        for (int k = 0; k < 2; k++) {
            size_t n = strlen(names[k]);
            if (!_strnicmp(key, names[k], n) && (key[n] == '\\' || key[n] == 0)) {
                *rest = key[n] ? key + n + 1 : "";
                return roots[i].h;
            }
        }
    }
    return NULL;
}

static const char *type_name(DWORD t)
{
    switch (t) {
    case REG_SZ:        return "REG_SZ";
    case REG_EXPAND_SZ: return "REG_EXPAND_SZ";
    case REG_DWORD:     return "REG_DWORD";
    case REG_QWORD:     return "REG_QWORD";
    case REG_MULTI_SZ:  return "REG_MULTI_SZ";
    case REG_BINARY:    return "REG_BINARY";
    default:            return "REG_NONE";
    }
}

static void show_value(const char *name, DWORD type, const BYTE *data, DWORD len)
{
    printf("    %-24s %-14s ", name[0] ? name : "(Default)", type_name(type));
    if (type == REG_SZ || type == REG_EXPAND_SZ)
        printf("%.*s", (int)len, (const char *)data);
    else if (type == REG_DWORD && len >= 4)
        printf("0x%lx (%lu)", *(const DWORD *)data, *(const DWORD *)data);
    else
        for (DWORD i = 0; i < len && i < 32; i++)
            printf("%02X", data[i]);
    printf("\n");
}

static int query(HKEY root, const char *sub, const char *full, const char *value)
{
    HKEY k;
    if (RegOpenKeyExA(root, sub, 0, KEY_READ, &k)) {
        printf("ERROR: The system was unable to find the specified registry key or value.\n");
        return 1;
    }
    printf("\n%s\n", full);
    BYTE data[1024];
    char name[256];
    if (value) {
        DWORD type, len = sizeof data - 1;
        if (RegQueryValueExA(k, value, NULL, &type, data, &len)) {
            printf("ERROR: The system was unable to find the specified registry key or value.\n");
            RegCloseKey(k);
            return 1;
        }
        show_value(value, type, data, len);
    } else {
        for (DWORD i = 0;; i++) {
            DWORD nlen = sizeof name, type, len = sizeof data - 1;
            if (RegEnumValueA(k, i, name, &nlen, NULL, &type, data, &len))
                break;
            show_value(name, type, data, len);
        }
        printf("\n");
        for (DWORD i = 0;; i++) {
            DWORD nlen = sizeof name;
            if (RegEnumKeyExA(k, i, name, &nlen, NULL, NULL, NULL, NULL))
                break;
            printf("%s\\%s\n", full, name);
        }
    }
    RegCloseKey(k);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        printf("REG QUERY | ADD | DELETE key [/v name] [/t type] [/d data]\n"
               "  key: HKLM\\..., HKCU\\..., HKCR\\..., HKU\\...\n"
               "  e.g. reg query \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\"\n");
        return 1;
    }
    const char *op = argv[1], *key = argv[2], *sub, *value = NULL, *type = "REG_SZ", *data = "";
    for (int i = 3; i + 1 < argc; i += 2) {
        if (!_stricmp(argv[i], "/v")) value = argv[i + 1];
        else if (!_stricmp(argv[i], "/t")) type = argv[i + 1];
        else if (!_stricmp(argv[i], "/d")) data = argv[i + 1];
    }
    HKEY root = root_of(key, &sub);
    if (!root) {
        printf("ERROR: Invalid key name.\n");
        return 1;
    }
    if (!_stricmp(op, "query"))
        return query(root, sub, key, value);
    if (!_stricmp(op, "add")) {
        HKEY k;
        if (RegCreateKeyExA(root, sub, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) {
            printf("ERROR: Access is denied.\n");
            return 1;
        }
        if (value) {
            if (!_stricmp(type, "REG_DWORD")) {
                DWORD v = strtoul(data, NULL, 0);
                RegSetValueExA(k, value, 0, REG_DWORD, (BYTE *)&v, 4);
            } else {
                RegSetValueExA(k, value, 0, !_stricmp(type, "REG_EXPAND_SZ") ? REG_EXPAND_SZ : REG_SZ,
                               (const BYTE *)data, (DWORD)strlen(data) + 1);
            }
        }
        RegCloseKey(k);
        printf("The operation completed successfully.\n");
        return 0;
    }
    if (!_stricmp(op, "delete")) {
        LSTATUS r;
        if (value) {
            HKEY k;
            r = RegOpenKeyExA(root, sub, 0, KEY_WRITE, &k);
            if (!r) {
                r = RegDeleteValueA(k, value);
                RegCloseKey(k);
            }
        } else {
            r = RegDeleteTreeA(root, sub);
        }
        printf(r ? "ERROR: The system was unable to find the specified registry key or value.\n"
                 : "The operation completed successfully.\n");
        return r ? 1 : 0;
    }
    printf("ERROR: Invalid syntax. Type REG for help.\n");
    return 1;
}
