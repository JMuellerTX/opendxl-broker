/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

#ifndef COREUTIL_H_
#define COREUTIL_H_

#include <string>

namespace dxl {
namespace broker {
namespace core {

/**
 * Iterates the wildcard patterns matching a topic, from the most specific one to "#". For example
 * "/foo/#", "/#" and "#" for the topic "/foo/bar". If the topic is a wildcard itself, only the less
 * specific ones are returned.
 */
class WildcardIterator
{
public:
    /**
     * Constructor
     *
     * @param   topic The topic
     */
    explicit WildcardIterator( const std::string& topic ) : m_wildcard( topic ) {}

    /**
     * Advances to the next wildcard pattern (has to be invoked prior to the first one as well)
     *
     * @return  Whether there is another wildcard pattern
     */
    bool next();

    /**
     * Returns the current wildcard pattern
     *
     * @return  The current wildcard pattern
     */
    const std::string& get() const { return m_wildcard; }

private:
    /** The topic, or the current wildcard pattern */
    std::string m_wildcard;
};

/**
 * Core messaging utility methods
 */
class CoreUtil
{    
public:
    /**
     * Whether the specified topic is a wildcard topic
     *
     * @param   topic The topic
     * @return  Whether the specified topic is a wildcard topic
     */
    static bool isWildcard( const char* topic );
};
    

} /* namespace core */
} /* namespace broker */
} /* namespace dxl */

#endif /*  COREUTIL_H_ */
