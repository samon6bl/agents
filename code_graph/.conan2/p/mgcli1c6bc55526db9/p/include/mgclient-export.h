
#ifndef MGCLIENT_EXPORT_H
#define MGCLIENT_EXPORT_H

#ifdef MGCLIENT_STATIC_DEFINE
#  define MGCLIENT_EXPORT
#  define MGCLIENT_NO_EXPORT
#else
#  ifndef MGCLIENT_EXPORT
#    ifdef mgclient_static_EXPORTS
        /* We are building this library */
#      define MGCLIENT_EXPORT 
#    else
        /* We are using this library */
#      define MGCLIENT_EXPORT 
#    endif
#  endif

#  ifndef MGCLIENT_NO_EXPORT
#    define MGCLIENT_NO_EXPORT 
#  endif
#endif

#ifndef MGCLIENT_DEPRECATED
#  define MGCLIENT_DEPRECATED __attribute__ ((__deprecated__))
#endif

#ifndef MGCLIENT_DEPRECATED_EXPORT
#  define MGCLIENT_DEPRECATED_EXPORT MGCLIENT_EXPORT MGCLIENT_DEPRECATED
#endif

#ifndef MGCLIENT_DEPRECATED_NO_EXPORT
#  define MGCLIENT_DEPRECATED_NO_EXPORT MGCLIENT_NO_EXPORT MGCLIENT_DEPRECATED
#endif

#if 0 /* DEFINE_NO_DEPRECATED */
#  ifndef MGCLIENT_NO_DEPRECATED
#    define MGCLIENT_NO_DEPRECATED
#  endif
#endif

#endif /* MGCLIENT_EXPORT_H */
