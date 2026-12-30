#ifndef LOGLIMITER_H_
#define LOGLIMITER_H_

#include <chrono>
#include <mutex>
#include <string>
#include <vector>
#include "MutexLock.h"

namespace dxl {
namespace broker {
namespace common {

/**
 * Returns text chosen by a client (such as a topic) in a form that is suitable for the log: limited
 * in length, and unable to forge log lines.
 *
 * @param   text The text
 * @return  The text for the log
 */
inline std::string toLogText( const char* text )
{
    const size_t maxLength = 200;
    std::string result;
    for( ; text && *text; text++ )
    {
        if( result.length() == maxLength )
        {
            return result + "...";
        }
        const unsigned char c = (unsigned char)*text;
        result += ( c < 0x20 || c == 0x7f ) ? '?' : *text;
    }
    return result;
}

/**
 * Limits how often something that a client can cause at will is logged. The occurrences in between
 * are counted, and reported along with the next one that is logged, or by reportPending() if there
 * is none. Instances have to be static, as they are never removed from the list of all instances.
 */
class LogLimiter
{
public:
    /** The log level of the occurrences */
    enum Level { LEVEL_INFO, LEVEL_WARN, LEVEL_ERROR };

    /**
     * Constructor
     *
     * @param   level The level the occurrences are logged with (for reportPending())
     * @param   what Describes the occurrences (for reportPending())
     */
    LogLimiter( Level level, const char* what ) :
        m_level( level ), m_what( what ), m_count( 0 ), m_logged( false )
    {
        MutexLock lock( &getInstancesMutex() );
        getInstances().push_back( this );
    }

    /**
     * Has to be invoked for each occurrence
     *
     * @return  The number of occurrences to log now (including this one), 0 if nothing is to be logged
     */
    unsigned long hit()
    {
        MutexLock lock( &m_mutex );

        m_count++;
        return takeCount();
    }

    /**
     * Reports the occurrences that were counted, but not logged since. Has to be invoked regularly.
     *
     * @param   report Invoked with the level, the description and the number of the occurrences to log
     *          now. It has to use that level: with another one the number could be missing in a log
     *          that contains the occurrences themselves.
     */
    template<typename F> static void reportPending( F report )
    {
        MutexLock lock( &getInstancesMutex() );

        const std::vector<LogLimiter*>& instances = getInstances();
        for( auto it = instances.begin(); it != instances.end(); ++it )
        {
            unsigned long count;
            {
                MutexLock instanceLock( &(*it)->m_mutex );
                count = (*it)->takeCount();
            }
            if( count > 0 )
            {
                report( (*it)->m_level, (*it)->m_what, count );
            }
        }
    }

private:
    /**
     * Returns the number of occurrences to log now, and resets it. The mutex has to be locked.
     *
     * @return  The number of occurrences to log now, 0 if there are none or the last ones were
     *          logged too recently
     */
    unsigned long takeCount()
    {
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        if( m_count == 0 || ( m_logged && now - m_lastLogged < std::chrono::seconds( 60 ) ) )
        {
            return 0;
        }

        const unsigned long count = m_count;
        m_count = 0;
        m_logged = true;
        m_lastLogged = now;
        return count;
    }

    /** Returns all instances */
    static std::vector<LogLimiter*>& getInstances()
    {
        static std::vector<LogLimiter*> instances;
        return instances;
    }

    /** Returns the mutex that protects the list of all instances */
    static std::mutex& getInstancesMutex()
    {
        static std::mutex mutex;
        return mutex;
    }

    /** The level the occurrences are logged with */
    Level m_level;
    /** Describes the occurrences */
    const char* m_what;
    /** The number of occurrences since the last one that was logged */
    unsigned long m_count;
    /** Whether an occurrence was logged so far */
    bool m_logged;
    /** When an occurrence was logged last */
    std::chrono::steady_clock::time_point m_lastLogged;
    /** Protects the state */
    std::mutex m_mutex;
};

} /* namespace common */
} /* namespace broker */
} /* namespace dxl */

#endif /* LOGLIMITER_H_ */
