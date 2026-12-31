/*
 * =====================================================================================
 *
 *       Filename:  stsymtab.cpp
 *
 *    Description:  implementations of CStSymbolTable, CStScope and CStSymbol classes
 *
 *        Version:  1.0
 *        Created:  10/16/2026 12:08:49 PM
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Ming Zhi( woodhead99@gmail.com )
 *   Organization:
 *
 *      Copyright:  2026 Ming Zhi( woodhead99@gmail.com )
 *
 *        License:  Licensed under GPL-3.0. You may not use this file except in
 *                  compliance with the License. You may find a copy of the
 *                  License at 'http://www.gnu.org/licenses/gpl-3.0.html'
 *
 * =====================================================================================
 */

#include "antlr4-runtime.h"
#include "defines.h"
using namespace rpcf;
#include "stsymtab.h"
#include "st_parser_ext.h"

namespace stc
{

bool AllowOverload( enumSymKind iKind )
{
    if( iKind & symProperty )
        return true;
    return false;
}

ObjPtr CStSymbol::GetDeclNode() const
{ return GetStObj( this->m_hDeclNode ); }

gint32 CStScope::AddSymbol( SymPtr pSymbol )
{
    gint32 ret = 0;
    do{
        if( pSymbol.IsEmpty() )
        {
            ret = -ENOENT;
            break;
        }
        CStSymbol* pSym = pSymbol;
        if( pSym == nullptr ||
            pSym->m_strName.empty() )
        {
            ret = -EINVAL;
            break;
        }
        auto& vec =
            m_mapSymbols[ pSym->m_strName ];

        bool bOverload =
            AllowOverload( pSym->m_eKind );

        if( !bOverload )
        {
            for( auto elem : vec )
            {
                if( pSym == elem )
                {
                    ret = -EEXIST;
                    break;
                }
            }
            if( ERROR( ret ) )
                break;
        }
        pSym->m_pScope = this;
        vec.push_back( pSymbol );
    }while( 0 );
    return ret;
}

ScopePtr CStSymbolTable::NewScopeInternal(
    enumScopeKind eKind, const std::string& strName )
{
    ScopePtr pScope( true );
    m_dequeScopes.push_back( pScope );
    pScope->m_eKind = eKind;
    pScope->m_strName = strName;
    return pScope;
}
void CStSymbolTable::WalkByKind(
    CStScope* pScope,
    enumSymKind eKind,
    bool bRecurse,
    SymVector& vecOut )
{
    if( pScope == nullptr )
        return;
    std::map< std::string, SymVector >::iterator itr;
    for( itr = pScope->m_mapSymbols.begin();
        itr != pScope->m_mapSymbols.end(); ++itr )
    {
        SymVector& vec = itr->second;
        for( guint32 i = 0; i < vec.size(); ++i )
        {
            CStSymbol* pSym = vec[ i ];
            if( pSym != nullptr &&
                ( eKind == symUnknown ||
                ( pSym->m_eKind & eKind ) != 0 ) )
                vecOut.push_back( vec[ i ] );
        }
    }
    if( !bRecurse )
        return;
    std::map< std::string, ScopePtr >::iterator itrC;
    for( itrC = pScope->m_mapChildren.begin();
        itrC != pScope->m_mapChildren.end(); ++itrC )
    {
        WalkByKind( itrC->second, eKind, true, vecOut );
    }
    return;
}

void CStSymbolTable::WalkByDataType(
    CStScope* pScope,
    const std::string& strTypeName,
    bool bRecurse,
    SymVector& vecOut )
{
    if( pScope == nullptr )
        return;
    std::map< std::string, SymVector >::iterator itr;
    for( itr = pScope->m_mapSymbols.begin();
        itr != pScope->m_mapSymbols.end(); ++itr )
    {
        SymVector& vec = itr->second;
        for( guint32 i = 0; i < vec.size(); ++i )
        {
            CStSymbol* pSym = vec[ i ];
            if( pSym == nullptr )
                continue;
            if( pSym->m_strTypeName == strTypeName )
                vecOut.push_back( vec[ i ] );
        }
    }
    if( !bRecurse )
        return;
    std::map< std::string, ScopePtr >::iterator itrC;
    for( itrC = pScope->m_mapChildren.begin();
        itrC != pScope->m_mapChildren.end(); ++itrC )
    {
        WalkByDataType( itrC->second, strTypeName, true, vecOut );
    }
    return;
}

void CStSymbolTable::DumpScope( CStScope* pScope,
    gint32 iDepth, std::string& strOut )
{
    if( pScope == nullptr )
        return;
    const char* szKind = "unknown";
    switch( pScope->m_eKind )
    {
    case scopeGlobal:
        szKind = "global";
        break;
    case scopeNamespace:
        szKind = "namespace";
        break;
    case scopePou:
        szKind = "pou";
        break;
    case scopeStruct:
        szKind = "struct";
        break;
    case scopeInterface:
        szKind = "interface";
        break;
    default:
        break;
    }
    std::string strIndent( iDepth * 2, ' ' );
    strOut += strIndent + szKind;
    if( !pScope->m_strName.empty() )
        strOut += " " + pScope->m_strName;
    strOut += " {\n";
    std::map< std::string, SymVector >::iterator itr;
    for( itr = pScope->m_mapSymbols.begin();
        itr != pScope->m_mapSymbols.end(); ++itr )
    {
        SymVector& vec = itr->second;
        for( guint32 i = 0; i < vec.size(); ++i )
        {
            CStSymbol* pSym = vec[ i ];
            if( pSym == nullptr )
                continue;
            strOut += strIndent + "  " +
                pSym->GetSymbolInfo() + "\n";
        }
    }
    std::map< std::string, ScopePtr >::iterator itrC;
    for( itrC = pScope->m_mapChildren.begin();
        itrC != pScope->m_mapChildren.end(); ++itrC )
    {
        DumpScope( itrC->second, iDepth + 1, strOut );
    }
    strOut += strIndent + "}\n";
    return;
}

gint32 CStSymbolTable::Declare(
    const std::string& strName,
    enumSymKind eKind,
    ObjPtr pDeclNode,
    SymPtr& pSymRet,
    const std::string& strTypeName,
    CStVarDeclNode::enumVarCategory eCategory )
{
    CStScope* pScope = GetCurrentScope();
    if( pScope == nullptr || strName.empty() )
        return -EINVAL;
    SymPtr pSym( true );
    pSym->m_strName = strName;
    pSym->m_eKind = eKind;
    pSym->m_eCategory = eCategory;
    pSym->m_strTypeName = strTypeName;
    gint32 ret = 0;
    ret = pScope->AddSymbol( pSym );
    if( ret == -EEXIST )
    {
        pSymRet = pScope->LookupLocal( strName );
        return ret;
    }
    pSym->m_iSeqNo = this->m_iSeqNo++;
    this->m_vecSymSeq.push_back( pSym );
    pSymRet = pSym;
    return ret;
}

SymPtr CStSymbolTable::DeclareScopeOwner(
    enumSymKind eKind,
    enumScopeKind eScopeKind,
    const std::string& strName,
    ObjPtr pDeclNode )
{
    SymPtr pSymbol;
    gint32 ret = Declare( strName,
        eKind, pDeclNode, pSymbol );
    if( ret == -EEXIST &&
        eKind == symNamespace )
    {
        // reenter a namespace
        PushScope( eScopeKind, strName );
        return pSymbol;
    }
    else if( ERROR( ret ) )
        return SymPtr();
    CStSymbol* pSym = pSymbol;
    if( pSym == nullptr )
        return pSymbol;
    ScopePtr pNewScope =
        PushScope( eScopeKind, strName );
    pSym->m_pDefScope = pNewScope;
    // link the new scope back to its owner symbol so code
    // inside it can tell which unit it belongs to ('THIS',
    // 'SUPER', duplicate checks, ...)
    if( !pNewScope.IsEmpty() )
        pNewScope->m_pSymbol = pSymbol;
    return pSymbol;
}

SymPtr CStSymbolTable::DeclareScopeOwner(
    enumSymKind eKind,
    enumScopeKind eScopeKind,
    const std::string& strName,
    ObjPtr pDeclNode,
    const USINGS_ARR& vecUsings )
{
    SymPtr pSym = DeclareScopeOwner(
        eKind, eScopeKind, strName, pDeclNode );
    if( pSym.IsEmpty() || vecUsings.empty() )
        return pSym;

    // use the current scope, not
    // pSym->m_pDefScope: a re-entered namespace
    // opens a new transient scope that differs
    // from the one recorded on the symbol
    ScopePtr pScope = GetCurrentScope();
    if( !pScope.IsEmpty() )
        pScope->PushUsingArr( vecUsings );
    return pSym;
}

gint32 CStSymbolTable::AddUnsolved(
    ObjPtr pCtx,
    RESOLVE_FUNC resolve,
    CStSymbol* pSym )
{
    // a node is queued at most once: its first
    // closure stays, and its symbol was already
    // moved to m_queUnresolvedSeq, so a repeated
    // registration must not push it again

    auto itrMap = m_mapUnresolved.find( pCtx );
    if( itrMap != m_mapUnresolved.end() )
        return -EEXIST;

    m_mapUnresolved.insert( { pCtx, resolve } );

    if( pSym == nullptr )
        return 0;

    auto itr = m_vecSymSeq.begin();
    while( itr != m_vecSymSeq.end() )
    {
        CStSymbol* pCurSym = *itr;
        if( pCurSym->m_iSeqNo == pSym->m_iSeqNo )
        {
            // save the pointer before erasing:
            // the iterator is invalid afterwards
            m_vecSymSeq.erase( itr );
            m_queUnresolvedSeq.push_back( pCurSym );
            break;
        }
        itr++;
    }
    return 0;
}

gint32 CStSymbolTable::ReaddUnsolved(
    ObjPtr pCtx,
    RESOLVE_FUNC resolve,
    CStSymbol* pSym )
{
    // a node is queued at most once: its first
    // closure stays, and its symbol was already
    // moved to m_queUnresolvedSeq, so a repeated
    // registration must not push it again
    auto itrMap = m_mapUnresolved.find( pCtx );
    if( itrMap == m_mapUnresolved.end() )
        return -ENOENT;

    auto itr = m_queUnresolvedSeq.begin();
    while( itr != m_queUnresolvedSeq.end() )
    {
        CStSymbol* pCurSym = *itr;
        if( pCurSym->m_iSeqNo == pSym->m_iSeqNo )
        {
            // save the pointer before erasing:
            // the iterator is invalid afterwards
            m_queUnresolvedSeq.erase( itr );
            m_queUnresolvedSeq.push_back( *itr );
            break;
        }
        itr++;
    }
    return 0;
}

void CStSymbolTable::AddSolved(
    ObjPtr pCtx, CStSymbol* pSym )
{
    m_mapUnresolved.erase( pCtx );
    if( pSym == nullptr )
        return;
    auto itr = m_queUnresolvedSeq.begin();
    while( itr != m_queUnresolvedSeq.end() )
    {
        CStSymbol* pCurSym = *itr;
        if( pCurSym->m_iSeqNo == pSym->m_iSeqNo )
        {
            // save the pointer before erasing:
            // the iterator is invalid afterwards
            m_queUnresolvedSeq.erase( itr );
            m_vecSymSeq.push_back( pCurSym );
            break;
        }
        itr++;
    }
}

SymPtr CStSymbolTable::Lookup(
    const std::string& strName ) const
{
    for( auto i = ( gint32 )m_stackScopes.size() - 1;
        i >= 0; --i )
    {
        SymPtr pSym =
            m_stackScopes[ i ]->LookupLocal( strName );
        if( !pSym.IsEmpty() )
            return pSym;
    }
    return SymPtr();
}

void CStSymbolTable::LookupAll(
    const std::string& strName,
    SymVector& vecOut ) const
{
    for( gint32 i = ( gint32 )m_stackScopes.size() - 1;
        i >= 0; --i )
    {
        m_stackScopes[ i ]->GetAllLocal(
            strName, vecOut );
    }
    return;
}

void CStSymbolTable::LookupAllLocal(
    const std::string& strName,
    SymVector& vecOut ) const
{
    if( m_stackScopes.size() )
        m_stackScopes.back()->GetAllLocal(
            strName, vecOut );
    return;
}

void CStSymbolTable::LookupAllLocal(
    const std::string& strName,
    ScopePtr pScope,
    SymVector& vecOut ) const
{
    if( pScope.IsEmpty() )
        pScope = GetCurrentScope();
    if( pScope.IsEmpty() )
        return;
    pScope->GetAllLocal( strName, vecOut );
    return;
}

SymPtr CStSymbolTable::LookupLocal(
    const std::string& strName,
    ScopePtr pScope ) const
{
    if( pScope.IsEmpty() )
        pScope = GetCurrentScope();
    if( pScope.IsEmpty() )
        return SymPtr();
    return pScope->LookupLocal( strName );
}

SymPtr CStSymbolTable::LookupQualified(
    const std::vector< std::string >& vecNames,
    bool bAbsolute ) const
{
    if( vecNames.empty() )
        return SymPtr();
    SymPtr pSym = bAbsolute ?
        m_pGlobal->LookupLocal( vecNames[ 0 ] ) :
        Lookup( vecNames[ 0 ] );
    for( guint32 i = 1; i < vecNames.size(); ++i )
    {
        CStSymbol* pCur = pSym;
        if( pCur == nullptr ||
            pCur->m_pDefScope == nullptr )
            return SymPtr();
        pSym = pCur->m_pDefScope->LookupLocal(
            vecNames[ i ] );
    }
    return pSym;
}

SymPtr CStSymbolTable::LookupQualified(
    const std::string& strFullName,
    bool bAbsolute ) const
{
    auto vecComps = BreakdownQualified(
        strFullName );
    if( vecComps.empty() )
        return SymPtr();
    return LookupQualified(
        vecComps, bAbsolute );
}


std::vector<std::string>
CStSymbolTable::BreakdownQualified(
    const std::string& strFullName) const
{
    std::vector<std::string> vecComponents;
    if (strFullName.empty())
        return vecComponents;

    std::string_view svPath(strFullName);
    size_t posStart = 0;

    // 1. Detect and normalize root escape prefixes
    if (svPath.substr(0, 2) == "_.")
    {
        vecComponents.push_back(
            GLOBAL_SCOPE_MARK );
        posStart = 2;
    }
    else if (svPath[0] == '.')
    {
        vecComponents.push_back(
            GLOBAL_SCOPE_MARK );
        posStart = 1;
    }

    // 2. Loop through and extract individual tokens
    size_t posEnd = strFullName.find('.', posStart);
    while (true) {
        std::string strPart =
            ( posEnd == std::string::npos )
            ? strFullName.substr(posStart)
            : strFullName.substr(
                posStart, posEnd - posStart);

        if (!strPart.empty()) {
            vecComponents.push_back(strPart);
        }

        if (posEnd == std::string::npos) {
            break;
        }
        posStart = posEnd + 1;
        posEnd = strFullName.find('.', posStart);
    }
    return vecComponents;
}


void CStSymbolTable::FindByKind(
    enumSymKind eKind,
    SymVector& vecOut,
    CStScope* pScope )
{
    if( pScope == nullptr )
        pScope = GetCurrentScope();
    WalkByKind( pScope,
        eKind, false, vecOut );
    return;
}

void CStSymbolTable::FindByKindAll(
    enumSymKind eKind,
    SymVector& vecOut,
    CStScope* pScope )
{
    if( pScope == nullptr )
        pScope = m_pGlobal;
    WalkByKind( pScope,
        eKind, true, vecOut );
    return;
}

void CStSymbolTable::FindByDataType(
    const std::string& strTypeName,
    SymVector& vecOut,
    CStScope* pScope )
{
    if( pScope == nullptr )
        pScope = GetCurrentScope();
    WalkByDataType( pScope,
        strTypeName, false, vecOut );
    return;
}

void CStSymbolTable::FindByDataTypeAll(
    const std::string& strTypeName,
    SymVector& vecOut,
    CStScope* pScope )
{
    if( pScope == nullptr )
        pScope = m_pGlobal;
    WalkByDataType( pScope,
        strTypeName, true, vecOut );
    return;
}

std::string CStSymbolTable::Dump()
{
    std::string strOut;
    DumpScope( m_pGlobal, 0, strOut );
    return strOut;
}

CStSymbolTable::CStSymbolTable()
{
    m_pGlobal = NewScopeInternal(
        scopeGlobal, GLOBAL_SCOPE_MARK );
    // the global scope is the bottom of the stack
    // and is never popped, so plain name lookup
    // always ends at the globals
    m_stackScopes.push_back( m_pGlobal );

    SymPtr pSym( true );
    pSym->m_strName = GLOBAL_SCOPE_MARK;
    pSym->m_eKind = symNamespace;
    pSym->m_pScope = m_pGlobal;
    ObjPtr pGlobalNode;
    pGlobalNode.NewObj(
        clsid( CStNamespaceDecl ) );
    RegStObj( pGlobalNode );
    auto pnsd = ( CStNamespaceDecl* )pGlobalNode;
    pSym->m_hDeclNode = pnsd->GetHandle();
    pnsd->m_pSymbol = pSym;
    m_pGlobal->m_pSymbol = pSym;
}

}
