/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

#include <cstring>
#include "core/include/CoreUtil.h"

using namespace dxl::broker::core;

/** {@inheritDoc} */
bool WildcardIterator::next()
{
    size_t length = m_wildcard.length();
    if( length == 1 && m_wildcard[0] == '#' )
    {
        return false;
    }

    // Do not find the wildcard itself again
    if( length >= 2 && m_wildcard[length - 1] == '#' && m_wildcard[length - 2] == '/' )
    {
        length -= 2;
    }

    const size_t slashPos = ( length > 0 ? m_wildcard.rfind( '/', length - 1 ) : std::string::npos );
    m_wildcard.resize( slashPos == std::string::npos ? 0 : slashPos + 1 );
    m_wildcard += '#';
    return true;
}

/** {@inheritDoc} */
bool CoreUtil::isWildcard( const char* topic )
{
    if( !topic )
    {
        return false;
    }

    int length = (int)strlen( topic );
    return ( length > 0 && topic[length-1] == '#' );
}

