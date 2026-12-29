# system/xc: the kernel's cryptography

17 exports: SHA-1, HMAC, RC4, DES and triple DES, RSA, and the table in which a title replaces them. The algorithms are plain functions over host memory (`sha1`, `des`, `big_numbers`);
`hashes`, `ciphers`, `public_keys` and `vector` are the exports around them.

**No key is in this folder**, of the console or of a title. The keys that the kernel exports as data (`XboxHDKey`, `XboxSignatureKey` and the others) are zeros,
or what the host program supplies ([`xe/identity.cpp`](../README.md)). So a title's own data that is signed on this port is good on this port, and what a console signed is not: the function says so, it does not pretend.

## Implemented

| | |
|---|---|
| `XcSHAInit` `XcSHAUpdate` `XcSHAFinal` | 116 bytes of the title's memory; ready for the next text after `XcSHAFinal` |
| `XcHMAC` | over two texts; a key of more than 64 bytes is cut, not hashed, as the kernel does |
| `XcRC4Key` `XcRC4Crypt` | 258 bytes of state |
| `XcDESKeyParity` `XcKeyTable` `XcBlockCrypt` `XcBlockCryptCBC` | DES and triple DES with three keys; the table of a key has the kernel's layout, for a title that keeps one in its data. Numbers of ciphers and operations that do not exist do what they do on a console |
| `XcPKEncPublic` `XcPKDecPrivate` `XcPKGetKeyLen` | RSA up to 16384 bits, with the kernel's key blobs ("RSA1", "RSA2"); the private operation goes by way of the two primes |
| `XcVerifyPKCS1Signature` | SHA-1 with the algorithm's name, with and without its empty parameter, and with no name |
| `XcModExp` | any length, odd and even moduli |
| `XcUpdateCrypto` | 16 places. What a title puts there is called by its import table and by nothing else; what `rom` gets are the kernel's own, also after a replacement |
| `XcCryptService` | the place that is empty in the console's table as well: 0 |

## Accepted and ignored

Nothing.

## Missing

Nothing of the 17.

## Where it differs from the console

- **A private key without its primes** is used with its private exponent and gives the right result; the console gives a wrong one.
- **A key that says it has more than 16384 bits** is refused with a line in the log; the console hangs.
- **Time.** The operations do not take the same time whatever the key is. They guard nothing here: the keys of a port are in its memory.

Not measured on a console: the order of the words in the state of SHA-1 and RC4 (a title that reads them itself would see it), and which of the two happens first when `XcUpdateCrypto` gets
both tables.

## Where the behaviour comes from

FIPS 180, FIPS 46-3, SP 800-67, RFC 2104, PKCS #1; big numbers after Knuth, "The Art of Computer Programming", volume 2. The prototypes and the size of the vector are nxdk's (CC0-1.0). The layout
of the DES table and of the RSA blobs, and what happens with operations that do not exist, were found from the digests that `xbox_kernel_test_suite` (GPL-3.0, read, nothing copied) has from a console.

## Tests

Through the address in the import table, as recompiled code calls. All of them run in CI (`legacy-x86`) on Linux and Windows on x86-64 and on Linux on arm64. No title of the console has
run on this part yet.

| `nue_test_legacy_xbox_system_...` | |
|---|---|
| `crypto_hashes` | the examples of FIPS 180 and RFC 2202, RFC 6229 at 0 and at 4096; each length from 0 to 200, in pieces of any size |
| `crypto_des` | published blocks, the tables of SP 800-17, the digests of a console for tables, blocks and chains |
| `crypto_rsa` | a key made for the test, both ways; signatures of the three shapes, spoiled ones, one that is signed here; 15 powers and divisions computed with Python's whole numbers |
| `crypto_vector` | that a replacement is called and may call what it replaces; the order of the 16 places |
