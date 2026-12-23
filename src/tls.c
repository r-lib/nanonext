// nanonext - C level - TLS and Random Data Functions --------------------------

#define NANONEXT_TLS
#include "nanonext.h"

// internals -------------------------------------------------------------------

static SEXP nano_hash_char(unsigned char *buf, const size_t sz) {

  static const char hex[] = "0123456789abcdef";
  SEXP out;
  char cbuf[sz + sz + 1];

  for (size_t i = 0; i < sz; i++) {
    cbuf[2 * i]     = hex[buf[i] >> 4];
    cbuf[2 * i + 1] = hex[buf[i] & 0x0f];
  }
  cbuf[sz + sz] = '\0';

  PROTECT(out = Rf_allocVector(STRSXP, 1));
  SET_STRING_ELT(out, 0, Rf_mkCharLenCE(cbuf, (int) (sz + sz), CE_NATIVE));

  UNPROTECT(1);
  return out;

}

// Random Data Generator -------------------------------------------------------

SEXP rnng_random(SEXP n, SEXP convert) {

  int sz = NA_INTEGER;
  switch (TYPEOF(n)) {
  case INTSXP:
  case LGLSXP:
  case REALSXP:
    sz = Rf_asInteger(n);
  }
  if (sz < 1 || sz > 1024)
    Rf_error("`n` must be an integer value between 1 and 1024");

  unsigned char buf[1024];
  const size_t len = (size_t) sz;

  for (size_t i = 0; i < len; i += sizeof(uint32_t)) {
    const uint32_t word = nng_random();
    const size_t rem = len - i;
    memcpy(buf + i, &word, rem < sizeof(word) ? rem : sizeof(word));
  }

  if (NANO_INTEGER(convert))
    return nano_hash_char(buf, len);

  SEXP out = Rf_allocVector(RAWSXP, sz);
  memcpy(RAW(out), buf, len);
  return out;

}

// TLS requests ----------------------------------------------------------------

// errors if TLS is requested in a build without it, before any other effects
SEXP rnng_tls_guard(SEXP url, SEXP tls) {
  nano_tls_guard(url, tls);
  return R_NilValue;
}

#ifdef NANONEXT_NO_TLS

#include "no_tls.h"

SEXP nano_no_tls(void) {
  Rf_error("%s", NANO_NO_TLS_MESSAGE);
  return R_NilValue;
}

int nano_url_secure(const nng_url *up) {

  static const char *schemes[] = {
    "https", "tls+tcp", "tls+tcp4", "tls+tcp6", "wss", "wss4", "wss6"
  };
  const char *scheme = nng_url_scheme(up);
  for (size_t i = 0; i < sizeof(schemes) / sizeof(schemes[0]); i++) {
    if (!strcmp(scheme, schemes[i]))
      return 1;
  }
  return 0;

}

void nano_tls_guard(SEXP url, SEXP tls) {

  if (tls != R_NilValue)
    nano_no_tls();

  nng_url *up;
  if (TYPEOF(url) != STRSXP || XLENGTH(url) == 0 || nng_url_parse(&up, CHAR(STRING_ELT(url, 0))))
    return;

  const int secure = nano_url_secure(up);
  nng_url_free(up);
  if (secure)
    nano_no_tls();

}

SEXP rnng_write_cert(SEXP cn, SEXP valid) {
  (void) cn;
  (void) valid;
  return nano_no_tls();
}

SEXP rnng_tls_config(SEXP client, SEXP server, SEXP pass, SEXP auth, SEXP version) {
  (void) client;
  (void) server;
  (void) pass;
  (void) auth;
  (void) version;
  return nano_no_tls();
}

#else

// Key Generation and Certificates ---------------------------------------------

// DER requires TRUE to be encoded as 0xff, and OpenSSL writes the value as given
#define NANO_DER_TRUE 0xff

typedef struct nano_cert_s {
  EVP_PKEY *key;
  X509 *crt;
  X509_NAME *name;
  ASN1_TIME *not_before;
  ASN1_TIME *not_after;
  BASIC_CONSTRAINTS *constraints;
  ASN1_OCTET_STRING *skid;
  AUTHORITY_KEYID *akid;
  GENERAL_NAMES *san;
  BIO *crt_pem;
  BIO *key_pem;
} nano_cert;

static void nano_cert_free(nano_cert *c) {

  EVP_PKEY_free(c->key);
  X509_free(c->crt);
  X509_NAME_free(c->name);
  ASN1_TIME_free(c->not_before);
  ASN1_TIME_free(c->not_after);
  BASIC_CONSTRAINTS_free(c->constraints);
  ASN1_OCTET_STRING_free(c->skid);
  AUTHORITY_KEYID_free(c->akid);
  GENERAL_NAMES_free(c->san);
  BIO_free(c->crt_pem);
  BIO_free(c->key_pem);

}

// a string type rather than an MBSTRING_* flag, as those limit a CN to 64 characters
static int nano_name_add(X509_NAME *name, int nid, int type, const char *value) {
  return X509_NAME_add_entry_by_NID(name, nid, type, (const unsigned char *) value, -1, -1, 0);
}

static int nano_san_add(GENERAL_NAMES *san, const char *cn) {

  GENERAL_NAME *gen = GENERAL_NAME_new();
  if (gen == NULL)
    return 0;

  int type = GEN_IPADD;
  ASN1_STRING *value = a2i_IPADDRESS(cn);
  if (value == NULL) {
    type = GEN_DNS;
    value = ASN1_IA5STRING_new();
    if (value == NULL || !ASN1_OCTET_STRING_set(value, (const unsigned char *) cn, (int) strlen(cn))) {
      ASN1_STRING_free(value);
      GENERAL_NAME_free(gen);
      return 0;
    }
  }
  GENERAL_NAME_set0_value(gen, type, value);

  if (sk_GENERAL_NAME_push(san, gen) <= 0) {
    GENERAL_NAME_free(gen);
    return 0;
  }
  return 1;

}

static int nano_ext_add(X509 *crt, int nid, int critical, void *value) {
  return X509_add1_ext_i2d(crt, nid, value, critical, X509V3_ADD_DEFAULT) == 1;
}

static int nano_cert_generate(nano_cert *c, const char *cn, const char *not_after) {

  unsigned char md[EVP_MAX_MD_SIZE];
  unsigned int mdlen;

  return
    (c->key = EVP_RSA_gen(4096)) != NULL &&
    (c->crt = X509_new()) != NULL &&
    X509_set_version(c->crt, X509_VERSION_3) &&
    ASN1_INTEGER_set(X509_get_serialNumber(c->crt), 1) &&
    X509_set_pubkey(c->crt, c->key) &&

    (c->name = X509_NAME_new()) != NULL &&
    nano_name_add(c->name, NID_commonName, V_ASN1_UTF8STRING, cn) &&
    nano_name_add(c->name, NID_organizationName, V_ASN1_UTF8STRING, "Nanonext") &&
    nano_name_add(c->name, NID_countryName, V_ASN1_PRINTABLESTRING, "JP") &&
    X509_set_subject_name(c->crt, c->name) &&
    X509_set_issuer_name(c->crt, c->name) &&

    (c->not_before = ASN1_TIME_new()) != NULL &&
    ASN1_TIME_set_string_X509(c->not_before, "20010101000000Z") &&
    X509_set1_notBefore(c->crt, c->not_before) &&
    (c->not_after = ASN1_TIME_new()) != NULL &&
    ASN1_TIME_set_string_X509(c->not_after, not_after) &&
    X509_set1_notAfter(c->crt, c->not_after) &&

    (c->constraints = BASIC_CONSTRAINTS_new()) != NULL &&
    (c->constraints->pathlen = ASN1_INTEGER_new()) != NULL &&
    ASN1_INTEGER_set(c->constraints->pathlen, 0) &&
    (c->constraints->ca = NANO_DER_TRUE) &&
    nano_ext_add(c->crt, NID_basic_constraints, 1, c->constraints) &&

    X509_pubkey_digest(c->crt, EVP_sha1(), md, &mdlen) &&
    (c->skid = ASN1_OCTET_STRING_new()) != NULL &&
    ASN1_OCTET_STRING_set(c->skid, md, (int) mdlen) &&
    nano_ext_add(c->crt, NID_subject_key_identifier, 0, c->skid) &&
    (c->akid = AUTHORITY_KEYID_new()) != NULL &&
    (c->akid->keyid = ASN1_OCTET_STRING_dup(c->skid)) != NULL &&
    nano_ext_add(c->crt, NID_authority_key_identifier, 0, c->akid) &&

    (c->san = GENERAL_NAMES_new()) != NULL &&
    nano_san_add(c->san, cn) &&
    nano_ext_add(c->crt, NID_subject_alt_name, 0, c->san) &&

    X509_sign(c->crt, c->key, EVP_sha256()) &&

    (c->crt_pem = BIO_new(BIO_s_mem())) != NULL &&
    PEM_write_bio_X509(c->crt_pem, c->crt) &&
    (c->key_pem = BIO_new(BIO_s_mem())) != NULL &&
    PEM_write_bio_PrivateKey_traditional(c->key_pem, c->key, NULL, NULL, 0, NULL, NULL);

}

static SEXP nano_bio_char(BIO *bio) {

  char *data;
  const long len = BIO_get_mem_data(bio, &data);
  return Rf_mkCharLenCE(data, (int) len, CE_NATIVE);

}

SEXP rnng_write_cert(SEXP cn, SEXP valid) {

  const char *common = CHAR(STRING_ELT(cn, 0));
  const char *until = CHAR(STRING_ELT(valid, 0));
  char not_after[16];

  if (*common == '\0')
    Rf_error("`cn` must not be an empty string");
  snprintf(not_after, sizeof(not_after), "%sZ", until);
  if (strlen(until) != 14 || !ASN1_TIME_set_string_X509(NULL, not_after))
    Rf_error("`valid` must be a date-time in 'yyyymmddhhmmss' format");

  SEXP vec, server, client;
  const char *names[] = {"server", "client", ""};
  PROTECT(vec = Rf_mkNamed(VECSXP, names));
  server = Rf_allocVector(STRSXP, 2);
  SET_VECTOR_ELT(vec, 0, server);
  client = Rf_allocVector(STRSXP, 2);
  SET_VECTOR_ELT(vec, 1, client);

  nano_cert cert = {0};
  ERR_clear_error();
  if (!nano_cert_generate(&cert, common, not_after)) {
    char buf[256];
    ERR_error_string_n(ERR_peek_last_error(), buf, sizeof(buf));
    nano_cert_free(&cert);
    ERR_clear_error();
    Rf_error("error generating certificate: %s", buf);
  }

  SET_STRING_ELT(server, 0, nano_bio_char(cert.crt_pem));
  SET_STRING_ELT(server, 1, nano_bio_char(cert.key_pem));
  SET_STRING_ELT(client, 0, STRING_ELT(server, 0));
  SET_STRING_ELT(client, 1, R_BlankString);

  nano_cert_free(&cert);
  ERR_clear_error();

  UNPROTECT(1);
  return vec;

}

// TLS Config ------------------------------------------------------------------

static nng_tls_version nano_tls_version(const int minor) {
  return minor == 2 ? NNG_TLS_1_2 : NNG_TLS_1_3;
}

static char *nano_tls_private_key(char *pem) {

  char *begin = pem;
  while ((begin = strstr(begin, "-----BEGIN ")) != NULL) {
    char *eol = strchr(begin, '\n');
    char *key = strstr(begin, "PRIVATE KEY-----");
    if (key != NULL && (eol == NULL || key < eol))
      return begin;
    begin += 11;
  }
  return NULL;

}

static int nano_tls_cert_key_file(nng_tls_config *cfg, const char *path, const char *pss) {

  // Preserve Mbed TLS compatibility for whitespace before PEM delimiters
  int xc = nng_tls_config_cert_key_file(cfg, path, pss);
  if (xc != NNG_ECRYPTO)
    return xc;

  FILE *stream = fopen(path, "rb");
  long len;
  if (stream == NULL)
    return xc;
  if (fseek(stream, 0, SEEK_END) || (len = ftell(stream)) <= 0 || fseek(stream, 0, SEEK_SET)) {
    fclose(stream);
    return xc;
  }

  const size_t sz = (size_t) len;
  char *pem = malloc(sz + 1);
  if (pem == NULL) {
    fclose(stream);
    return NNG_ENOMEM;
  }
  if (fread(pem, 1, sz, stream) != sz) {
    free(pem);
    fclose(stream);
    return xc;
  }
  fclose(stream);
  pem[sz] = '\0';

  char *key = nano_tls_private_key(pem);
  xc = nng_tls_config_own_cert(cfg, pem, key == NULL ? pem : key, pss);
  free(pem);
  return xc;

}

SEXP rnng_tls_config(SEXP client, SEXP server, SEXP pass, SEXP auth, SEXP version) {

  const nng_tls_auth_mode mod = NANO_INTEGER(auth) ? NNG_TLS_AUTH_MODE_REQUIRED : NNG_TLS_AUTH_MODE_OPTIONAL;
  const int *ver = INTEGER_RO(version);
  R_xlen_t usefile;
  nng_tls_config *cfg = NULL;
  int xc;
  const char *crl, *file, *key, *pss;
  SEXP xp;

  if (client != R_NilValue) {
    file = CHAR(STRING_ELT(client, 0));
    usefile = XLENGTH(client);
    if ((xc = nng_tls_config_alloc(&cfg, NNG_TLS_MODE_CLIENT)) ||
        (xc = nng_tls_config_auth_mode(cfg, mod)))
      goto fail;

    if (usefile > 1) {
      crl = CHAR(STRING_ELT(client, 1));
      if ((xc = nng_tls_config_ca_chain(cfg, file, strncmp(crl, "", 1) ? crl : NULL)))
        goto fail;
    } else {
      file = R_ExpandFileName(file);
      if ((xc = nng_tls_config_ca_file(cfg, file)))
        goto fail;
    }

  } else if (server != R_NilValue) {
    file = CHAR(STRING_ELT(server, 0));
    usefile = XLENGTH(server);
    pss = pass != R_NilValue ? CHAR(STRING_ELT(pass, 0)) : NULL;
    if ((xc = nng_tls_config_alloc(&cfg, NNG_TLS_MODE_SERVER)) ||
        (xc = nng_tls_config_auth_mode(cfg, mod)))
      goto fail;

    if (usefile > 1) {
      key = CHAR(STRING_ELT(server, 1));
      if ((xc = nng_tls_config_own_cert(cfg, file, key, pss)))
        goto fail;
    } else {
      file = R_ExpandFileName(file);
      if ((xc = nano_tls_cert_key_file(cfg, file, pss)))
        goto fail;
    }

  } else {
    if ((xc = nng_tls_config_alloc(&cfg, NNG_TLS_MODE_CLIENT)) ||
        (xc = nng_tls_config_auth_mode(cfg, NNG_TLS_AUTH_MODE_NONE)))
      goto fail;
  }

  if ((xc = nng_tls_config_version(cfg, nano_tls_version(ver[0]), nano_tls_version(ver[XLENGTH(version) - 1]))))
    goto fail;

  PROTECT(xp = R_MakeExternalPtr(cfg, nano_TlsSymbol, R_NilValue));
  R_RegisterCFinalizerEx(xp, tls_finalizer, TRUE);
  Rf_classgets(xp, Rf_mkString("tlsConfig"));
  if (client != R_NilValue) {
    Rf_setAttrib(xp, R_SpecSymbol, Rf_mkString("client"));
    Rf_setAttrib(xp, R_ModeSymbol, Rf_mkString(mod == NNG_TLS_AUTH_MODE_REQUIRED ? "required" : "optional"));
  } else if (server != R_NilValue) {
    Rf_setAttrib(xp, R_SpecSymbol, Rf_mkString("server"));
    Rf_setAttrib(xp, R_ModeSymbol, Rf_mkString(mod == NNG_TLS_AUTH_MODE_REQUIRED ? "required" : "optional"));
  } else {
    Rf_setAttrib(xp, R_SpecSymbol, Rf_mkString("client"));
    Rf_setAttrib(xp, R_ModeSymbol, Rf_mkString("none"));
  }

  UNPROTECT(1);
  return xp;

  fail:
  if (cfg != NULL)
    nng_tls_config_free(cfg);
  ERROR_OUT(xc);

}

#endif

// utils -----------------------------------------------------------------------

SEXP rnng_version(void) {

#ifdef NANONEXT_NO_TLS
  const char *tls = "none (built without TLS)";
#else
  const char *tls = nng_tls_engine_description();
#endif
  SEXP version;
  PROTECT(version = Rf_allocVector(STRSXP, 2));
  SET_STRING_ELT(version, 0, Rf_mkChar(nng_version()));
  SET_STRING_ELT(version, 1, Rf_mkChar(tls));
  UNPROTECT(1);

  return version;

}
