//
//                  Simu5G
//
// Authors: Giovanni Nardini, Giovanni Stea, Antonio Virdis (University of Pisa)
//
// This file is part of a software released under the license included in file
// "license.pdf". Please read LICENSE and README files before using it.
// The above files and the present reference are part of the software itself,
// and cannot be removed from it.
//

#include "stack/pdcp_rrc/ConnectionsTable.h"

namespace simu5g {

LogicalCid ConnectionsTable::find_entry(uint32_t srcAddr, uint32_t dstAddr, uint16_t typeOfService)
{
    return find_entry(srcAddr, dstAddr, typeOfService, NO_DIRECTION);
}

LogicalCid ConnectionsTable::find_entry(uint32_t srcAddr, uint32_t dstAddr, uint16_t typeOfService, uint16_t dir)
{
    auto it = table_.find(ConnectionKey(srcAddr, dstAddr, typeOfService, dir));
    return it != table_.end() ? it->second : 0xFFFF;
}

void ConnectionsTable::create_entry(uint32_t srcAddr, uint32_t dstAddr, uint16_t typeOfService, LogicalCid lcid)
{
    create_entry(srcAddr, dstAddr, typeOfService, NO_DIRECTION, lcid);
}

void ConnectionsTable::create_entry(uint32_t srcAddr, uint32_t dstAddr, uint16_t typeOfService, uint16_t dir, LogicalCid lcid)
{
    table_[ConnectionKey(srcAddr, dstAddr, typeOfService, dir)] = lcid;
}

} //namespace

