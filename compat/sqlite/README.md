The four Apache-licensed indexing and kana normalization files come from
`external/sqlite/android` at CM10.1 commit
`a683f4e10e5f64ccb2d65468f6fcdbb0bdb198f7`. Only the code point normalization
part of PhoneticStringUtils is used. MIUI 7 ContactsProvider calls the
two-argument SQLite function even on an empty account. The wrapper compiles
the function into the existing Android extension object for the target.
