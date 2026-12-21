// SPDX-License-Identifier: Apache-2.0
// Keep the CM11 extension initialization and add the two-argument function
// required by the MIUI ContactsProvider for alphabetic section headers.
#define register_android_functions timelm_base_android_functions
#include "sqlite3_android.cpp"
#undef register_android_functions

#include "PhoneticStringUtils.cpp"
#include "PhonebookIndex.cpp"

static void phonebookIndex(sqlite3_context* ctx, int argc, sqlite3_value** values) {
    if (argc != 2) return;
    const char* text = reinterpret_cast<const char*>(sqlite3_value_text(values[0]));
    const char* locale = reinterpret_cast<const char*>(sqlite3_value_text(values[1]));
    if (!text || !*text || !locale) return;
    UCharIterator iter;
    uiter_setUTF8(&iter, text, -1);
    UChar result[64];
    UBool error = FALSE;
    const int capacity = sizeof(result) / sizeof(result[0]);
    int length = android::GetPhonebookIndex(&iter, locale, result, capacity, &error);
    if (!error && length > 0 && length <= capacity)
        sqlite3_result_text16(ctx, result, length * sizeof(result[0]), SQLITE_TRANSIENT);
}

extern "C" int register_android_functions(sqlite3* handle, int utf16Storage) {
    int rc = timelm_base_android_functions(handle, utf16Storage);
    if (rc != SQLITE_OK) return rc;
    return sqlite3_create_function(handle, "GET_PHONEBOOK_INDEX", 2, SQLITE_UTF8,
                                   NULL, phonebookIndex, NULL, NULL);
}
