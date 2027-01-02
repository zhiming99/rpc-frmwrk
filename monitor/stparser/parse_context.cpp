/*
 * =====================================================================================
 *
 *       Filename:  parse_context.cpp
 *
 *    Description:  implementations of classes for parser context
 *
 *        Version:  1.0
 *        Created:  10/06/2026 10:11:37 PM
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

#include <iostream>
#include <fstream>
#include <string>
#include <filesystem>
#include <regex>
#include <strings.h>
#include "antlr4-runtime.h"
#include "stlexer.h"
#include "stparser.h"
#include "pragma.h"
#include "defines.h"
#include "parse_context.h"
#include "pragma_expr/pragma_exprLexer.h"

using namespace rpcf;
extern stc::CStParseContext* g_pParseCtx;
namespace stc
{

std::string CStIncludeManager::ResolveIncludePath(
    const std::string& strPath ) const
{
    namespace fs = std::filesystem;
    
    if( strPath.empty() )
        return std::string( "" );

    fs::path pathTarget( strPath );

    // Verify absolute paths instantly
    if( pathTarget.is_absolute() )
    {
        if( fs::exists( pathTarget ) )
            return fs::canonical( 
                pathTarget ).string();
        return std::string( "" );
    }

    // 1. Resolve relative to active file dir
    if( !m_vecIncludeStack.empty() )
    {
        gint32 iActiveIdx = 
            m_vecIncludeStack.back();
            
        if( iActiveIdx >= 0 && 
            iActiveIdx < static_cast<gint32>(
                m_vecFileRegistry.size()) )
        {
            fs::path pathCurrentFile( 
                m_vecFileRegistry[iActiveIdx]
                    .m_strAbsolutePath );
                    
            fs::path pathParentDir = 
                pathCurrentFile.parent_path();
                
            fs::path pathCombined = 
                pathParentDir / pathTarget;

            if( fs::exists( pathCombined ) )
            {
                return fs::canonical( 
                    pathCombined ).string();
            }
        }
    }

    // 2. Iterate registered -I flags
    for( const auto& strSearchDir : m_vecSearchPaths )
    {
        if( strSearchDir.empty() )
            continue;

        fs::path pathBase( strSearchDir );
        fs::path pathCombined = 
            pathBase / pathTarget;

        if( fs::exists( pathCombined ) )
            return fs::canonical( 
                pathCombined ).string();
    }

    // 3. Check current execution working dir
    if( fs::exists( pathTarget ) )
    {
        return fs::canonical( 
            pathTarget ).string();
    }

    return std::string( "" );
}

bool CStIncludeManager::IsCyclicInclude(
    const std::string& strAbsolutePath,
    int32_t& outExistingIdx)
{
    namespace fs = std::filesystem;
    if (!fs::exists(strAbsolutePath))
        return false;

    std::string strCanonical =
        fs::canonical(strAbsolutePath).string();

    // Find if it already exists in the registry
    int32_t iFoundIdx = -1;
    for (const auto& fileInfo : m_vecFileRegistry)
    {
        if (fileInfo.m_strAbsolutePath == strCanonical)
        {
            iFoundIdx = fileInfo.m_iFileIdx;
            break;
        }
    }

    if (iFoundIdx != -1)
    {
        outExistingIdx = iFoundIdx;
        // If the registered index is currently
        // sitting inside the active stack, it's a
        // loop!
        auto it = std::find(
            m_vecIncludeStack.begin(),
            m_vecIncludeStack.end(),
            iFoundIdx);
        return (it != m_vecIncludeStack.end());
    }

    outExistingIdx = -1;
    return false;
}

int32_t CStIncludeManager::RegisterNewFile(
    const std::string& strAbsolutePath)
{
    namespace fs = std::filesystem;
    CStFileInfo info;
    info.m_strAbsolutePath =
        fs::canonical(strAbsolutePath).string();

    info.m_iFileIdx =
        static_cast<int32_t>(m_vecFileRegistry.size());

    m_vecFileRegistry.push_back(info);
    return info.m_iFileIdx;
}

bool CStTokenPipeline::InjectIncludeStream(
    const std::string& strFilePath,
    antlr4::Token* pOriginalIncludeToken,
    size_t nInsertIndex )
{
    gint32 iFileIdx = -1;

    // Cyclic verification
    if( m_pIncludeMgr->IsCyclicInclude(
        strFilePath, iFileIdx ) )
    {
        std::cerr << "stparsr error: Cyclic include detected on file: " 
            << strFilePath << "\n";
        return false;
    }

    if (iFileIdx == -1)
        iFileIdx = m_pIncludeMgr->RegisterNewFile(
            strFilePath );

    m_pIncludeMgr->PushFile(iFileIdx);

    // Standard ANTLR file stream payload
    // extraction pass
    auto pFileStream = std::make_unique<
        std::ifstream>( strFilePath );
    if( !pFileStream->is_open() )
    {
        std::cerr << "stparser error: Unable to open file stream: "
            << strFilePath << "\n";
        m_pIncludeMgr->PopFile();
        return false;
    }

    auto pInput = std::make_unique
        <antlr4::ANTLRInputStream>( *pFileStream );

    auto pLexer = std::make_unique<stlexer>( pInput.get() );

    auto pTokenStream = std::make_unique
        <antlr4::CommonTokenStream>( pLexer.get() );
    pTokenStream->fill();

    std::vector<antlr4::Token*> vecRawTokens =
        pTokenStream->getTokens();

    m_vecIncludeStreams.push_back(
        std::move( pTokenStream ) );

    m_vecStreams.push_back( std::move( pInput ) );
    m_vecLexers.push_back( std::move( pLexer ) );
    m_vecFileStreams.push_back(
        std::move( pFileStream ) );

    std::vector<CStToken> vecFileTokens;
    vecFileTokens.reserve( vecRawTokens.size() + 1 );

    size_t stFileLastLine = 1;

    for( auto* pTok : vecRawTokens )
    {
        if (pTok->getType() == antlr4::Token::EOF)
            continue;

        CStToken cstTok;

        cstTok.m_pOriginalToken = pTok;

        cstTok.m_iFileIdx = iFileIdx;

        cstTok.m_stOrigLine = pTok->getLine();

        cstTok.m_stCharPos =
            pTok->getCharPositionInLine();

        cstTok.m_stVirtualLine =
            m_stGlobalLineCounter + (pTok->getLine() - 1);

        stFileLastLine = pTok->getLine();

        vecFileTokens.push_back( cstTok );
    }

    m_stGlobalLineCounter += stFileLastLine;

    // Append your cloned endmarker pragma token
    // directly behind this file's payload
    if (pOriginalIncludeToken != nullptr)
    {
        CStToken endMarkerTok;

        std::string strText =
            "{endincl '" + strFilePath + "'}";

        auto pFactory = antlr4::
            CommonTokenFactory::DEFAULT.get();

        auto pUnique = pFactory->create(
            {nullptr, nullptr},
            stlexer::TOK_PRAGMA, strText,
            antlr4::Token::DEFAULT_CHANNEL,
            0, 0, 0, 0 );

        endMarkerTok.m_pBackup =
            std::move( pUnique );

        endMarkerTok.m_pOriginalToken =
            endMarkerTok.m_pBackup.get();

        endMarkerTok.m_iFileIdx =
            m_pIncludeMgr->GetParentFileIdx();

        endMarkerTok.m_stOrigLine =
            pOriginalIncludeToken->getLine();

        endMarkerTok.m_stCharPos =
            pOriginalIncludeToken->getCharPositionInLine();

        endMarkerTok.m_stVirtualLine =
            m_stGlobalLineCounter;

        endMarkerTok.m_eVirtualType =
            ECStVirtualTokenType::EndIncludeMarker;

        endMarkerTok.m_strMarkerPath = strText;

        m_vecMasterTokens[ nInsertIndex ] = endMarkerTok;
    }

    // Safely insert all wrapped tokens inline
    // directly ahead of the include token's spot
    m_vecMasterTokens.insert(
        m_vecMasterTokens.begin() + nInsertIndex,
        vecFileTokens.begin(),
        vecFileTokens.end()
    );

    return true;
}

// --- ANTLR4 Core Stream Interface ---

// Helper method to find the next valid
// token on the target channel
ssize_t CStPragmaFilteringTokenStream::
GetNextTokenOnChannel(
    ssize_t sstStartIdx,
    ssize_t sstDirection )
{
    if( m_pPipeline == nullptr )
        return -1;

    auto& vecMaster =
        m_pPipeline->m_vecMasterTokens;
    ssize_t sstMax = static_cast<ssize_t>
        ( vecMaster.size());

    ssize_t sstCurr = sstStartIdx;
    while( sstCurr >= 0 &&
       sstCurr < sstMax )
    {
        auto* pTok =
            vecMaster[sstCurr].m_pOriginalToken;

        // Verify token sits on the
        // DEFAULT_CHANNEL (usually 0)
        if( pTok != nullptr )
        {
            if( pTok->getType() == antlr4::Token::EOF )
                return sstCurr;

            if( pTok->getChannel() ==
                    antlr4::Token::DEFAULT_CHANNEL )
                return sstCurr;
        }

        sstCurr += sstDirection;
    }

    return -1;
}

// Refactored lookahead supporting
// channel filters
antlr4::Token*
CStPragmaFilteringTokenStream::LT(
    ssize_t k )
{
    if( m_pPipeline == nullptr ||
        k == 0 )
    {
        return nullptr;
    }

    ssize_t direction = 1;
    if( k < 0 )
    {
        // Handle negative lookback
        // if needed by reversing search
        direction = -1;
        k = -k;
    }

    ssize_t sstCurrIdx = static_cast<ssize_t>
        ( m_stCurrentIndex );

    ssize_t sstFoundIdx = -1;
    ssize_t sstCount = 0;

    // Advance k times across matching
    // channel tokens
    if( direction < 0 )
        sstCurrIdx--;
    while( sstCount < k )
    {
        sstFoundIdx = GetNextTokenOnChannel(
                sstCurrIdx, direction );

        if( sstFoundIdx == -1 )
        {
            if( direction > 0 )
                return m_pPipeline-> m_pEofToken.get();
            else
                return nullptr;
        }

        sstCount++;
        sstCurrIdx = sstFoundIdx + direction;
    }

    return m_pPipeline->
        m_vecMasterTokens[sstFoundIdx]
            .m_pOriginalToken;
}


bool CStPragmaFilteringTokenStream::EvaluateInclude(
    const std::string& strIncText )
{
    antlr4::ANTLRInputStream input(strIncText);
    pragma_exprLexer lexer(&input);
    antlr4::CommonTokenStream tokens(&lexer);

    // Use the extended parser with predicates
    CStPragmaParser parser(&tokens);

    parser.SetParseContext( m_pContext );

    // Invoke the root rule of your micro-grammar
    // to build the parse tree.  This triggers the
    // LL(*) state machine over the pragma
    // expression tokens.
    auto pTree = parser.include_directive();
    if (pTree == nullptr)
        return false;

    CStPragmaEvaluator evaluator( m_pContext );
    std::any anyResult = evaluator.visit(pTree);

    // Extract and return the underlying boolean
    // value safely.
    try
    {
        bool bOutcome =
            std::any_cast<bool>(anyResult);
        return bOutcome;
    }
    catch (const std::bad_any_cast& e)
    {
        std::cerr << "stparser error: 'include' directive did not compile. Default to false\n";
        return false;
    }
    return false;
}

gint32 CStPragmaFilteringTokenStream::HandlePragma(
    CStToken* pPragmaToken )
{
    auto pToken =
        pPragmaToken->m_pOriginalToken;
    guint32 dwType = pToken->getType();
    if( dwType == stlexer::TOK_PRAGMA )
    {
        std::string strText =
            pToken->getText();

        std::regex reIf(
            "^\\{[ \t]*if[ \t]+",
            std::regex_constants::icase );

        std::regex reInclude(
            "^\\{[ \t]*include[ \t]+",
            std::regex_constants::icase );

        std::regex reEndIncl(
            "^\\{[ \t]*endincl[ \t]*}?",
            std::regex_constants::icase );


        // Handle conditional pruning blocks
        if( std::regex_search( strText, reIf ) )
        {
            /*size_t nStartIndex = pTokens->index();

            size_t nNextIndex = 
                ProcessAndPruneWholeBlock(
                    pTokens, nStartIndex );

            pTokens->seek( nNextIndex );
            */
            return 1;
        }

        // Handle End of Include marker token
        // boundary transitions
        if( std::regex_search( strText, reEndIncl ) )
        {
            size_t nStartIndex = this->index();

            auto pPipeline =
                this->GetPipeLine();
            auto pIncMgr =
                pPipeline->GetIncludeManager();

            if( pIncMgr != nullptr )
            {
                gint32 iParentIdx =
                    pIncMgr->GetParentFileIdx();

                auto& vecMaster =
                    pPipeline->m_vecMasterTokens;
                if( vecMaster.size() > nStartIndex )
                {
                    auto& oToken =
                        vecMaster[ nStartIndex ];
                    if( oToken.m_iFileIdx ==
                        iParentIdx )
                    {
                        pIncMgr->PopFile();
                    }
                }
            }

            // Advance past the marker token
            // seamlessly so it does not trigger
            // parser errors
            this->consume();
            return 1;
        }

        // Handle standalone inline active
        // inclusion paths if skipped or evaluated
        // on the fly
        if( std::regex_search( strText, reInclude ) )
        {
            // Optional: Handle inline processing
            // steps if needed or skip active
            // markers
            std::string strClause =
                strText.substr(1, strText.size() - 2);
            EvaluateInclude( strClause );
        }
    }
    return 0;
}
// Refactored consume tracking
void CStPragmaFilteringTokenStream::consume()
{
    if( m_pPipeline == nullptr )
        return;

    if( m_stCurrentIndex == ( size_t )-1 )
        return;

    // Locate the current active token
    // position on the default channel
    ssize_t sstActiveIdx = GetNextTokenOnChannel(
            m_stCurrentIndex, 1 );

    if( sstActiveIdx != -1 )
    {
        // Advance past the consumed token
        m_stCurrentIndex = GetNextTokenOnChannel(
            sstActiveIdx + 1, 1 );
        if( m_stCurrentIndex == ( size_t )-1 )
            return;
    }
    else
    {
        return;
    }
    auto& vecMaster =
        m_pPipeline->m_vecMasterTokens;

    auto dwIdx = m_stCurrentIndex;
    auto itr = vecMaster.begin() + dwIdx;
    while( itr != vecMaster.end() )
    {
        auto& oToken = *itr;
        auto pToken = oToken.m_pOriginalToken;
        if( pToken->getChannel() !=
            antlr4::Token::DEFAULT_CHANNEL )
        {
            itr++;
            dwIdx++;
            continue;
        }
        if( pToken->getType() !=
            stlexer::TOK_PRAGMA )
            break;
        auto iSavedIdx = m_stCurrentIndex;
        seek( dwIdx );
        if( HandlePragma( &oToken ) == 0 )
            seek( iSavedIdx );
        break;
    }
}


size_t CStPragmaFilteringTokenStream::LA(
    ssize_t k)
{
    antlr4::Token* pTok = LT(k);
    if( pTok != nullptr )
    {
        return pTok->getType();
    }
    return antlr4::Token::INVALID_TYPE;
}

antlr4::Token* CStPragmaFilteringTokenStream::get(
    size_t index) const
{
    if( m_pPipeline == nullptr || 
        index >= m_pPipeline->
            m_vecMasterTokens.size() )
    {
        return m_pPipeline->m_pEofToken.get();
    }
    return m_pPipeline->
        m_vecMasterTokens[index]
            .m_pOriginalToken;
}

size_t CStPragmaFilteringTokenStream::size()
{
    return m_pPipeline != nullptr ? 
        m_pPipeline->m_vecMasterTokens.size() : 0;
}

size_t CStPragmaFilteringTokenStream::index()
{
    return m_stCurrentIndex;
}

void CStPragmaFilteringTokenStream::seek(
    size_t index)
{
    m_stCurrentIndex = index;
}

antlr4::TokenSource* 
CStPragmaFilteringTokenStream::getTokenSource() const
{
    if( m_pPipeline != nullptr )
        return m_pPipeline->m_pRootTokenSource;
    return nullptr;
}

// --- Range Text Extractions ---

std::string CStPragmaFilteringTokenStream::getText()
{
    if( m_pPipeline == nullptr || 
        m_pPipeline-> m_vecMasterTokens.empty() ) 
        return "";

    auto& vecMaster = 
        m_pPipeline->m_vecMasterTokens;

    return getText(
        vecMaster.front().m_pOriginalToken, 
        vecMaster.back().m_pOriginalToken);
}

std::string CStPragmaFilteringTokenStream::getText(
    antlr4::RuleContext* ctx)
{
    if( ctx == nullptr )
        return "";

    auto* pParserCtx = dynamic_cast<
        antlr4::ParserRuleContext*>( ctx );
        
    if( pParserCtx == nullptr )
        return "";

    return getText( 
        pParserCtx->start, pParserCtx->stop );
}

std::string CStPragmaFilteringTokenStream::getText(
    const antlr4::misc::Interval& interval)
{
    if( m_pPipeline == nullptr || 
        m_pPipeline->
            m_vecMasterTokens.empty() ) 
    {
        return "";
    }
    size_t stStart = 
        static_cast<size_t>(interval.a);
    size_t stStop  = 
        static_cast<size_t>(interval.b);
    
    auto& vecMaster = 
        m_pPipeline->m_vecMasterTokens;
    if( stStart >= vecMaster.size() ) 
        return "";

    if( stStop >= vecMaster.size() ) 
    {
        stStop = vecMaster.size() - 1;
    }
    
    return getText(
        vecMaster[stStart].m_pOriginalToken, 
        vecMaster[stStop].m_pOriginalToken);
}

// Finds the absolute index of a token pointer
// inside the master tracking vector database
ssize_t CStPragmaFilteringTokenStream::
FindMasterVectorIndex(
    antlr4::Token* pTargetTok ) const
{
    if( pTargetTok == nullptr ||
        m_pPipeline == nullptr )
    {
        return -1;
    }

    auto& vecMaster =
        m_pPipeline->m_vecMasterTokens;

    auto it = std::find_if(
        vecMaster.begin(),
        vecMaster.end(),
        [pTargetTok](const CStToken& wrapped) {
            return wrapped.m_pOriginalToken ==
                   pTargetTok;
        });

    if( it != vecMaster.end() )
    {
        return std::distance(
            vecMaster.begin(), it );
    }

    return -1;
}

// Fixed continuous range text extraction layout
std::string CStPragmaFilteringTokenStream::getText(
    antlr4::Token* start,
    antlr4::Token* stop )
{
    if( start == nullptr ||
        m_pPipeline == nullptr )
    {
        return std::string( "" );
    }

    // Resolve the true absolute vector locations
    ssize_t sstStartIdx =
        FindMasterVectorIndex( start );
    ssize_t sstStopIdx = ( stop != nullptr ?
        FindMasterVectorIndex( stop ): -1 );

    if( sstStartIdx == -1 ||
        ( sstStartIdx > sstStopIdx && 
          sstStopIdx >= 0 ) )
    {
        return std::string( "" );
    }

    // Single virtual {endincl} payload intercept
    if( sstStartIdx == sstStopIdx )
    {
        const CStToken& oCStTok =
            m_pPipeline->
                m_vecMasterTokens[sstStartIdx];

        if( oCStTok.m_eVirtualType ==
            ECStVirtualTokenType::
                EndIncludeMarker )
        {
            return oCStTok.m_strMarkerPath;
        }
    }

    if( sstStopIdx == -1 )
        sstStopIdx = sstStartIdx;

    std::string strResult = "";
    for( ssize_t i = sstStartIdx;
         i <= sstStopIdx; ++i )
    {
        const CStToken& oCStTok =
            m_pPipeline->
                m_vecMasterTokens[i];

        if( oCStTok.m_eVirtualType ==
            ECStVirtualTokenType::
                EndIncludeMarker )
        {
            strResult +=
                oCStTok.m_strMarkerPath;
        }
        else if( oCStTok.m_pOriginalToken
                 != nullptr )
        {
            // Includes all channels (comments/WS)
            strResult += oCStTok.
                m_pOriginalToken->getText();
        }
    }
    return strResult;
}


// Establishes a speculative lookahead 
// checkpoint and returns a unique marker ID
ssize_t CStPragmaFilteringTokenStream::mark()
{
    // ANTLR4 expects a unique index tracking 
    // marker. Returning the current absolute 
    // stream index acts as a perfect marker ID.
    return static_cast<ssize_t>(
        m_stCurrentIndex );
}

// Releases a previously allocated checkpoint
void CStPragmaFilteringTokenStream::
    release( ssize_t marker )
{
    // Because our vector buffer is stable 
    // and managed inside m_vecMasterTokens, 
    // no physical allocation occurs during 
    // mark(). This can be a safe no-op block.
    (void)marker; 
}

// Returns the active source stream identifier 
// text for diagnostic compilers log formatters
std::string CStPragmaFilteringTokenStream::
    getSourceName() const
{
    std::string strDefault(
        "CStVirtualEngineStream" );

    if( m_pPipeline == nullptr )
        return strDefault;

    auto& ts = 
        m_pPipeline->m_pRootTokenSource;

    if( ts != nullptr )
        return ts->getSourceName();
    
    return strDefault;
}

gint32 CStParseContext::DeclareNamespace(
    const std::string& strFirst,
    const std::vector<stparser::Namespace_nameContext*>& rest) 
{
    gint32 ret = 0;
    do{
        // Construct the complete trailing path
        std::vector< std::string > vecComps;
        vecComps.push_back( strFirst );
        for( size_t i = 0; i < rest.size(); i++ )
            vecComps.push_back( rest[i]->getText() );

        bool bCreate = false;
        for( auto strName : vecComps )
        {
            SymVector sv;
            m_oSymTab.FindByKind( symNamespace, sv );
            stdstr strDup;
            if( sv.size() )
            {
                auto it = std::find_if(
                    sv.begin(), sv.end(),
                    [ strName ](const SymPtr& pSym) {
                        return pSym->m_strName == strName;
                    });
                if( it != sv.end() )
                {
                    SymPtr pDup = *it;
                    sv.clear();
                    sv.push_back( pDup );
                }
                else
                {
                    sv.clear();
                }
            }

            if( sv.empty() )
            {
                ObjPtr pObj;
                ret = pObj.NewObj(
                    clsid( CStNamespaceDecl ) );
                if( ERROR( ret ) )
                    break;
                auto pnsd = ( CStNamespaceDecl* )pObj;
                bCreate = true;
                auto pSym = m_oSymTab.DeclareScopeOwner(
                    symNamespace,
                    scopeNamespace,
                    strName, pObj );
                if( !pSym.IsEmpty() )
                {
                    pnsd->m_pSymbol = pSym;
                    auto pScope =
                        m_oSymTab.GetCurrentScope();
                    pScope->m_pSymbol = pSym;
                }
                RegStObj( pObj );
                continue;
            }
            else if( !sv.empty() && bCreate )
            {
                std::cerr << "stparser error: Duplicated namespace name'"
                    << strName << "'\n";
                ret = -EEXIST;
                break;
            }
            else
            {
                SymPtr pSym = sv[0];
                if( pSym.IsEmpty() )
                {
                    std::cerr << "stparser error: Scope object is empty '"
                        << strName << "'\n";
                    ret = -EFAULT;
                    break;
                }
                ScopePtr pScope( pSym->m_pDefScope );
                m_oSymTab.PushScope( pScope );
            }
        }

    }while( 0 );
    return ret;
}

void CStParseContext::LeaveNamespace(
    const std::string& strFirst,
    const std::vector<stparser::Namespace_nameContext*>& rest)
{
    // Calculate the total number of layers pushed: 1
    // (for strFirst) + number of trailing parts
    size_t uTotalLayers = 1 + rest.size();

    // Safely unwind the LIFO scope stack layers
    for (size_t i = 0; i < uTotalLayers; ++i)
        m_oSymTab.PopScope();
}

std::string GetReconstructedText(
    antlr4::ParserRuleContext* pCtx,
    antlr4::TokenStream* pTokens,
    size_t offset,
    size_t roffset )
{
    if (!pCtx || !pTokens ||
        !pCtx->start || !pCtx->stop) {
        return "";
    }

    std::string strResult = "";
    size_t uStartIdx =
        pCtx->start->getTokenIndex() + offset;
    size_t uStopIdx =
        pCtx->stop->getTokenIndex() - roffset;

    // Loop through the token pipeline indices
    // sequentially
    for (size_t i = uStartIdx; i <= uStopIdx; ++i) {
        antlr4::Token* pTok = pTokens->get(i);
        if (!pTok ||
            ( pTok->getType() == antlr4::Token::EOF ) ||
            ( pTok->getChannel() !=
                antlr4::Token::DEFAULT_CHANNEL ) )
            continue;

        std::string strTokText = pTok->getText();
        if (strTokText.empty())
            continue;

        if (!strResult.empty()) {
            strResult += ",";
        }
        strResult += strTokText;
    }

    return strResult;
}

ObjPtr ResolveNsPrefix(
    const std::vector<std::string>& vecNames,
    void* pctx,
    size_t& iPos,
    enumPathStop& eStop,
    CStScope* pBaseScope )
{
    ObjPtr pResult;
    iPos = ( size_t )-1;
    eStop = pathStopUnresolved;

    if( vecNames.empty() || pctx == nullptr )
        return pResult;

    auto pCtx = reinterpret_cast
        < CStParseContext* >( pctx );
    auto& ost = pCtx->m_oSymTab;

    CStScope* pStartScope = pBaseScope;
    if( pStartScope == nullptr )
        pStartScope = ost.GetCurrentScope();
    CStScope* pCurScope = pStartScope;

    bool bAbsolute =
        ( vecNames[0] == GLOBAL_SCOPE_MARK );
    size_t iStartIdx = bAbsolute ? 1 : 0;

    while( pCurScope != nullptr || bAbsolute )
    {
        CStScope* pSearchRunner =
            ( !bAbsolute ? pCurScope
            : ( CStScope* )ost.GetGlobalScope() );

        SymPtr pLastNs;
        size_t iLastIdx = ( size_t )-1;
        bool bChainValid = true;

        for( size_t i = iStartIdx;
            i < vecNames.size(); ++i )
        {
            const std::string& strName = vecNames[i];
            SymVector vecSyms;
            ost.FindByKind(symNamespace,
                vecSyms, pSearchRunner);

            CStScope* pNextScope = nullptr;
            SymPtr pNextNs;
            for( auto& elem : vecSyms )
            {
                if( elem->m_strName == strName )
                {
                    pNextScope = elem->m_pDefScope;
                    pNextNs = elem;
                    break;
                }
            }

            if( pNextScope == nullptr )
            {
                bChainValid = false;
                break; // Break component chain loop
            }

            pLastNs = pNextNs;
            iLastIdx = i;
            pSearchRunner = pNextScope;
        }

        if (bChainValid)
        {
            if( iLastIdx == ( size_t )-1 )
            {
                // only the absolute root marker was
                // given
                iPos = 0;
                ScopePtr pGlobal = ost.GetGlobalScope();
                if( pGlobal.IsEmpty() ||
                    pGlobal->m_pSymbol.IsEmpty() )
                    return pResult;
                eStop = pathStopResolved;
                return ObjPtr( pGlobal->m_pSymbol );
            }
            iPos = iLastIdx;
            eStop = pathStopResolved;
            return ObjPtr( pLastNs );
        }

        // The namespace prefix ends at this level.  Do
        // not fall back to outer scopes, or they would
        // shadow the locally bound first component.
        // Tell the two possible stops apart: a
        // non-namespace symbol means the caller
        // continues in pLastNs's scope, while a
        // missing symbol means the name is not
        // declared yet (a using directive may retry it
        // later).
        if( iLastIdx != ( size_t )-1 )
        {
            iPos = iLastIdx;
            if( iLastIdx + 1 < vecNames.size() )
            {
                SymPtr pNextSym = pSearchRunner->LookupLocal(
                    vecNames[ iLastIdx + 1 ] );
                if( !pNextSym.IsEmpty() &&
                    pNextSym->m_eKind != symNamespace )
                    eStop = pathStopNonNamespace;
            }
            return GetStObj( pLastNs->m_hDeclNode );
        }

        // If forced absolute or already at root, fail
        if (bAbsolute ||
            pCurScope == ost.GetGlobalScope())
            break;

        // Fall back one level up the lexical tree
        pCurScope = pCurScope->m_pParent;

        // Final fallback step: Try the absolute root
        if (pCurScope == nullptr)
            bAbsolute = true;
    }

    // Nothing matched at all: anchor at the global
    // namespace for an absolute path, otherwise at the
    // namespace enclosing the scope resolution started
    // from.
    if( bAbsolute )
    {
        iPos = 0;
        ScopePtr pGlobal = ost.GetGlobalScope();
        if( pGlobal.IsEmpty() ||
            pGlobal->m_pSymbol.IsEmpty() )
            return pResult;
        return GetStObj(
            pGlobal->m_pSymbol->m_hDeclNode );
    }

    CStScope* pScope = pStartScope;
    while( pScope != nullptr )
    {
        if( ( pScope->m_eKind == scopeNamespace ||
            pScope->m_eKind == scopeGlobal ) &&
            !pScope->m_pSymbol.IsEmpty() )
            return GetStObj(
                pScope->m_pSymbol->m_hDeclNode );
        pScope = pScope->m_pParent;
    }

    return pResult; // Return null if unfound
}

static std::vector< USINGS_ARR >&
GetUsingsArr( CStScope* pScope )
{
    static std::vector< USINGS_ARR > vecEmpty;
    if( pScope == nullptr )
        return vecEmpty;
    return pScope->m_vecUsingsArrs; 
}

gint32 ResolveUsingNs(
    void* pctx, ObjPtr pScopeIn )
{
    gint32 ret = 0;
    do{
        auto pCtx = reinterpret_cast
            < CStParseContext* >( pctx );
        auto& ost = pCtx->m_oSymTab;
        DebugPrint( ret, "Entering ResolveUsingNs" );
        bool bUnresolved = false;
        auto pScope = pScopeIn;
        if( pScope.IsEmpty() )
            pScope = ost.GetCurrentScope();
        auto vecUsingsArr = GetUsingsArr( pScope );
        for( auto& vecUsings : vecUsingsArr )
        {
            for( auto pObj : vecUsings )
            {
                CStUsingDirective* pud = pObj;
                if( pud == nullptr )
                    continue;
                auto& vecNames = pud->m_vecNamespaces;
                for( auto& elem: vecNames )
                {
                    if( !elem.second.IsEmpty() )
                        continue;

                    auto vecComps = 
                        ost.BreakdownQualified( elem.first );

                    if( vecComps.empty() )
                        continue;

                    // The directive's path is relative to the
                    // scope that declares it.
                    size_t iPos = 0;
                    enumPathStop eStop = pathStopUnresolved;
                    ObjPtr pSym = ResolveNsPrefix(
                        vecComps, pctx, iPos, eStop, pScope );
                    if( !pSym.IsEmpty() &&
                        eStop == pathStopResolved )
                    {
                        elem.second = pSym;
                        DebugPrint( 0,
                        "Resoved namespace reference %s",
                        elem.first.c_str() );
                    }
                    else
                    {
                        DebugPrint( 0,
                        "undefined namespace reference %s",
                        elem.first.c_str() );
                        bUnresolved = true;
                    }
                }
            }
        }
        if( bUnresolved )
        {
            ret = -ENOENT;
            break;
        }
    }while( 0 );
    return ret;
}

// symUnknown acts as a wildcard so the same lookup engine can
// serve both typed references and untyped symbolic references.
static bool IsSymbolKindMatch(
    CStSymbol* pSym, enumSymKind eKind )
{
    if( pSym == nullptr )
        return false;
    if( eKind == symUnknown )
        return true;
    // eKind is a bit mask of acceptable kinds
    return ( pSym->m_eKind & eKind ) != 0;
}

gint32 ResolveTypeRef( CStParseContext* pCtx,
    const std::vector<std::string>& vecNames,
    enumSymKind eKind,
    CStScope* pCurScope,
    SymPtr& pSym )
{
    pSym.Clear();

    if( vecNames.empty() || pCtx == nullptr )
        return -EINVAL;

    auto& ost = pCtx->m_oSymTab;
    const std::string& strName = vecNames.back();

    bool bAbsolute = false;
    if( vecNames[ 0 ] == GLOBAL_SCOPE_MARK )
        bAbsolute = true;

    if( bAbsolute && vecNames.size() == 1 )
    {
        std::cerr << "stparser error: invalid '_'\n"; 
        return -EINVAL;
    }

    std::vector<std::string> vecPrefixPath;
    size_t uStart = bAbsolute ? 1 : 0;
    if (vecNames.size() > 1)
        vecPrefixPath.insert(vecPrefixPath.begin(),
            vecNames.begin() + uStart,
            vecNames.end() - 1);

    // 2. ABSOLUTE PATH LOOKUP ENGINE
    if( bAbsolute )
    {
        ScopePtr pScope = ost.GetGlobalScope();
        bool bChainValid = true;

        for( const auto& strPart : vecPrefixPath )
        {
            SymVector vecOut;
            ost.LookupAllLocal(
                strPart, pScope, vecOut );
            ScopePtr pNextScope;
            for( auto elem : vecOut )
            {
                if( elem->m_strName == strPart && 
                    elem->m_eKind == symNamespace )
                {
                    pNextScope = elem->m_pDefScope;
                    break;
                }
            }
            if( pNextScope.IsEmpty() )
            {
                bChainValid = false;
                break;
            }
            pScope = pNextScope;
        }

        if( bChainValid && !pScope.IsEmpty() )
        {
            SymVector vecOut;
            ost.LookupAllLocal(
                strName, pScope, vecOut );
            for( auto elem : vecOut )
            {
                if( IsSymbolKindMatch( elem, eKind ) &&
                    elem->m_strName == strName )
                {
                    pSym = elem;
                    return 0;
                }
            }
        }
        return -ENOENT;
    }

    // 3. RELATIVE LOOKUP, ST STYLE
    // A USING directive makes the names of the nominated
    // namespace usable as if they were declared in the scope
    // that holds the directive.  The search therefore stays
    // level by level: at each lexical level its own
    // declarations are tried first, then its USING lists,
    // and only then the enclosing scope is visited.
    ScopePtr pStartScope = ( pCurScope == nullptr ?
        ost.GetCurrentScope(): ScopePtr( pCurScope ) );
    pCurScope = pStartScope;

    // Resolve strName through the USING lists of one scope.
    // Returns true and sets pSym on the first match.
    auto ResolveInUsings =
        [ & ]( CStScope* pUsingScope )->bool
    {
        for( auto& vecUsings : GetUsingsArr( pUsingScope ) )
        {
            for( auto pObj : vecUsings )
            {
                CStUsingDirective* pud = pObj;
                if( pud == nullptr )
                    continue;

                for( auto& elem : pud->m_vecNamespaces )
                {
                    // pNsScope is the namespace the USING
                    // directive imports from.
                    ScopePtr pNsScope;

                    if( !elem.second.IsEmpty() )
                    {
                        // Already resolved by ResolveUsingNs
                        SymPtr pNs( elem.second );
                        if( pNs.IsEmpty() ||
                            pNs->m_eKind != symNamespace )
                            continue;
                        pNsScope = pNs->m_pDefScope;
                    }
                    else
                    {
                        // The directive's path is relative to the
                        // scope that declares it, not to the scope
                        // the type reference appears in.
                        auto vecComps =
                            ost.BreakdownQualified( elem.first );
                        if( vecComps.empty() )
                            continue;

                        size_t iPos = 0;
                        enumPathStop eStop =
                            pathStopUnresolved;
                        ObjPtr pObjNs = ResolveNsPrefix(
                            vecComps, pCtx, iPos, eStop,
                            pUsingScope );
                        if( pObjNs.IsEmpty() ||
                            eStop != pathStopResolved )
                            continue;

                        SymPtr pNs( pObjNs );
                        if( pNs.IsEmpty() ||
                            pNs->m_eKind != symNamespace ||
                            pNs->m_pDefScope == nullptr )
                            continue;

                        // Cache it for the retries and for other
                        // references to the same USING directive.
                        elem.second = pObjNs;
                        pNsScope = pNs->m_pDefScope;
                    }

                    if( pNsScope.IsEmpty() )
                        continue;

                    // The remaining prefix components are
                    // namespace members of the imported
                    // namespace, so look them up locally.
                    bool bPathOk = true;
                    for( const auto& strPart :
                        vecPrefixPath )
                    {
                        SymVector vecOut;
                        ost.LookupAllLocal(
                            strPart, pNsScope, vecOut );
                        ScopePtr pNext;
                        for( auto pOut : vecOut )
                        {
                            if( pOut->m_strName == strPart &&
                                pOut->m_eKind == symNamespace )
                            {
                                pNext = pOut->m_pDefScope;
                                break;
                            }
                        }
                        if( pNext.IsEmpty() )
                        {
                            bPathOk = false;
                            break;
                        }
                        pNsScope = pNext;
                    }

                    if( !bPathOk || pNsScope.IsEmpty() )
                        continue;

                    SymVector vecOut;
                    ost.LookupAllLocal(
                        strName, pNsScope, vecOut );
                    for( auto pOut : vecOut )
                    {
                        if( IsSymbolKindMatch( pOut, eKind ) &&
                            pOut->m_strName == strName )
                        {
                            pSym = pOut;
                            return true;
                        }
                    }
                }
            }
        }
        return false;
    };

    while( pCurScope != nullptr )
    {
        // 3a. the declarations of this scope
        ScopePtr pRunScope = pCurScope;
        bool bPathOk = true;

        for( const auto& strPart : vecPrefixPath )
        {
            SymVector vecOut;
            ost.LookupAllLocal(
                strPart, pRunScope, vecOut );
            ScopePtr pNext;
            for( auto elem : vecOut )
            {
                if( elem->m_strName == strPart &&
                    elem->m_eKind == symNamespace )
                {
                    pNext = elem->m_pDefScope;
                    break;
                }
            }
            if( pNext.IsEmpty() )
            {
                bPathOk = false;
                break;
            }
            pRunScope = pNext;
        }

        if( bPathOk && !pRunScope.IsEmpty() )
        {
            SymVector vecOut;
            ost.LookupAllLocal(
                strName, pRunScope, vecOut );
            for( auto elem : vecOut )
            {
                if( IsSymbolKindMatch( elem, eKind ) &&
                    elem->m_strName == strName )
                {
                    pSym = elem;
                    return 0;
                }
            }
        }

        // 3b. the names this scope imports
        if( ResolveInUsings( pCurScope ) )
            return 0;

        pCurScope = pCurScope->m_pParent;
    }

    return -ENOENT;
}

enum enumRefMatch
{
    refMatchNone = 0,
    refMatchFull,
    refMatchPartial,   // a prefix bound, the rest are members
};

// Resolve vecNames[uStart..] against one scope, descending into
// the scope opened by each matched symbol. When a component is
// not a scope declaration (a member of a struct/FB instance),
// the scan stops and reports a partial match: pSym is the last
// component that resolved and iOffset the index of the first
// unresolved one.
static enumRefMatch ResolvePathInScope(
    CStSymbolTable& ost,
    const std::vector<std::string>& vecNames,
    size_t uStart,
    CStScope* pScope,
    SymPtr& pSym, gint32& iOffset,
    enumSymKind eKind = symUnknown )
{
    pSym.Clear();
    iOffset = -1;

    for( size_t i = uStart; i < vecNames.size(); i++ )
    {
        const std::string& strName = vecNames[ i ];
        if( strName.empty() )
            break;

        SymVector vecOut;
        ost.LookupAllLocal( strName, pScope, vecOut );

        CStSymbol* pFound = nullptr;
        bool bLast = ( i + 1 == vecNames.size() );
        for( auto pOut : vecOut )
        {
            if( pOut->m_strName != strName )
                continue;
            // an intermediate namespace component is
            // part of the path, not the target: it
            // does not have to match the requested
            // kind mask
            bool bPathComp = !bLast &&
                pOut->m_eKind == symNamespace &&
                pOut->m_pDefScope != nullptr;
            if( !bPathComp &&
                !IsSymbolKindMatch( pOut, eKind ) )
                continue;
            if( pFound == nullptr )
                pFound = pOut;
            // prefer the symbol that opens a scope
            if( pOut->m_pDefScope != nullptr )
            {
                pFound = pOut;
                break;
            }
        }

        if( pFound == nullptr )
        {
            // the prefix bound in this scope, but this
            // component is not a declaration: it is a
            // member
            if( pSym.IsEmpty() )
                return refMatchNone;
            iOffset = ( gint32 )i;
            return refMatchPartial;
        }

        pSym = pFound;
        if( i + 1 == vecNames.size() )
            return refMatchFull;

        if( pFound->m_pDefScope == nullptr )
        {
            // a value-like symbol: the remaining
            // components are members of its type
            iOffset = ( gint32 )( i + 1 );
            return refMatchPartial;
        }
        pScope = pFound->m_pDefScope;
    }

    return refMatchNone;
}

// The nearest enclosing scope owned by a function block or a
// class, or an empty ScopePtr when the statement is not inside
// one. 'THIS' and 'SUPER' are only defined there; method and
// block scopes in between are skipped.
static ScopePtr FindStMemberScope(
    ScopePtr pScope )
{
    while( !pScope.IsEmpty() )
    {
        if( !pScope->m_pSymbol.IsEmpty() )
        {
            enumSymKind eKind =
                pScope->m_pSymbol->m_eKind;
            if( eKind == symFunctionBlock ||
                eKind == symClass )
                return pScope;
        }
        pScope = pScope->m_pParent;
    }
    return pScope;
}

gint32 ResolveSymbolicRef(
    CStParseContext* pCtx,
    const std::vector<stdstr>& vecNames,
    SymPtr& pSym, gint32& iOffset,
    CStScope* pCurScope,
    enumSymKind eKind )
{
    pSym.Clear();
    iOffset = -1;
    if( pCtx == nullptr || vecNames.empty() )
        return -EINVAL;

    auto& ost = pCtx->m_oSymTab;

    bool bAbsolute = ( vecNames[ 0 ] == GLOBAL_SCOPE_MARK );
    if( bAbsolute && vecNames.size() == 1 )
        return -EINVAL;
    size_t uStart = bAbsolute ? 1 : 0;

    if( bAbsolute )
    {
        ScopePtr pGlobal = ost.GetGlobalScope();
        if( pGlobal.IsEmpty() )
            return -ENOENT;
        auto eMatch = ResolvePathInScope(
            ost, vecNames, uStart, pGlobal,
            pSym, iOffset, eKind );
        // refMatchPartial leaves the last matched symbol and
        // the first unresolved component in pSym/iOffset
        if( eMatch == refMatchFull )
            return 0;
        return -ENOENT;
    }

    ScopePtr pScope = ( pCurScope == nullptr ?
        ost.GetCurrentScope() : ScopePtr( pCurScope ) );

    // 'THIS' (case-insensitive) denotes the instance
    // of the enclosing function block or class. Its
    // members live in the scope that owns that unit,
    // not in an inner block scope, so the lookup
    // starts there and never walks further out.
    if( strcasecmp( vecNames[ 0 ].c_str(), "THIS" ) == 0 )
    {
        ScopePtr pThisScope = FindStMemberScope( pScope );

        // 'THIS' outside an FB or a class is a semantic error:
        // no later resolving attempt can turn it into a valid
        // reference
        if( pThisScope.IsEmpty() )
            return -EINVAL;

        // bare 'THIS': the instance itself
        pSym = pThisScope->m_pSymbol;
        if( vecNames.size() == 1 )
            return 0;

        enumRefMatch eMatch = ResolvePathInScope(
            ost, vecNames, 1, pThisScope, pSym, iOffset,
            eKind );
        if( eMatch == refMatchFull )
            return 0;
        if( eMatch == refMatchPartial )
            return -ENOENT;

        // the first member did not resolve; report
        // 'THIS' itself as the bound prefix so the
        // caller can still tell which instance the
        // members belong to
        pSym = pThisScope->m_pSymbol;
        iOffset = 1;
        return -ENOENT;
    }

    // 'SUPER' (case-insensitive) denotes the base
    // function block or class of the enclosing unit.
    // The base type name comes from the unit's
    // declaration, and its members are looked up in
    // the scope the base type owns.
    if( strcasecmp( vecNames[ 0 ].c_str(), "SUPER" ) == 0 )
    {
        ScopePtr pThisScope =
            FindStMemberScope( pScope );
        // 'SUPER' outside an FB or a class is a
        // semantic error, same as 'THIS'
        if( pThisScope.IsEmpty() )
            return -EINVAL;

        SymPtr pUnit = pThisScope->m_pSymbol;
        std::string strBase;
        bool bHasDecl = false;
        SymPtr pBase;
        ObjPtr pAst = GetStObj( pUnit->m_hDeclNode );
        if( !pUnit->m_hDeclNode == INVALID_HANDLE &&
            ( pAst->GetClsid() ==
                clsid( CStFunctionBlockDecl ) ||
            pAst->GetClsid() ==
                clsid( CStClassDecl ) ) )
        {
            bHasDecl = true;
            CStClassDecl* pFb = pAst;
            if( pFb != nullptr )
            {
                strBase = pFb->m_strExtends;
                if( pFb->m_hBaseType != INVALID_HANDLE )
                {
                    CStPouDeclNode* pNode =
                        GetStObj( pFb->m_hBaseType );
                    pBase = pNode->m_pSymbol;
                }
            }
        }
        if( strBase.empty() )
        {
            // an FB whose declaration has no EXTENDS
            // clause can never have a SUPER, so do not
            // ask the caller to retry; without a
            // declaration node there is still nothing
            // to judge, and a class node is not built
            // yet, so those cases stay retryable
            return bHasDecl ? -EINVAL : -ENOENT;
        }

        if( pBase.IsEmpty() )
        {
            // the base type is visible where the
            // derived type is declared, i.e. in the
            // parent scope of the unit
            std::vector< std::string > vecBase =
                ost.BreakdownQualified( strBase );
            if( vecBase.empty() )
                return -ENOENT;

            gint32 ret = ResolveTypeRef(
                pCtx, vecBase, symUnknown,
                pThisScope->m_pParent, pBase );
            if( ERROR( ret ) || pBase.IsEmpty() ||
                pBase->m_pDefScope == nullptr )
                return -ENOENT;
        }

        // bare 'SUPER': the base type itself
        pSym = pBase;
        if( vecNames.size() == 1 )
            return 0;

        enumRefMatch eMatch = ResolvePathInScope(
            ost, vecNames, 1, pBase->m_pDefScope,
            pSym, iOffset, eKind );
        if( eMatch == refMatchFull )
            return 0;
        if( eMatch == refMatchPartial )
            return -ENOENT;

        // the first member did not resolve; report
        // 'SUPER' itself as the bound prefix
        pSym = pBase;
        iOffset = 1;
        return -ENOENT;
    }

    while( !pScope.IsEmpty() )
    {
        // 1. the declarations of this scope
        enumRefMatch eMatch = ResolvePathInScope(
            ost, vecNames, uStart, pScope,
            pSym, iOffset, eKind );
        if( eMatch == refMatchFull )
            return 0;
        if( eMatch == refMatchPartial )
            return -ENOENT;

        // 2. the names this scope imports
        for( auto& vecUsings : GetUsingsArr( pScope ) )
        {
            for( auto pObj : vecUsings )
            {
                CStUsingDirective* pud = pObj;
                if( pud == nullptr )
                    continue;
                for( auto& elem : pud->m_vecNamespaces )
                {
                    ScopePtr pNsScope;
                    if( !elem.second.IsEmpty() )
                    {
                        SymPtr pNs( elem.second );
                        if( pNs.IsEmpty() ||
                            pNs->m_eKind != symNamespace )
                            continue;
                        pNsScope = pNs->m_pDefScope;
                    }
                    else
                    {
                        auto vecComps =
                            ost.BreakdownQualified( elem.first );
                        if( vecComps.empty() )
                            continue;

                        size_t iPos = 0;
                        enumPathStop eStop =
                            pathStopUnresolved;
                        ObjPtr pObjNs = ResolveNsPrefix(
                            vecComps, pCtx, iPos, eStop, pScope );
                        if( pObjNs.IsEmpty() ||
                            eStop != pathStopResolved )
                            continue;

                        SymPtr pNs( pObjNs );
                        if( pNs.IsEmpty() ||
                            pNs->m_eKind != symNamespace ||
                            pNs->m_pDefScope == nullptr )
                            continue;

                        // cache the resolved namespace for
                        // the retries and other references
                        elem.second = pObjNs;
                        pNsScope = pNs->m_pDefScope;
                    }

                    if( pNsScope.IsEmpty() )
                        continue;

                    SymPtr pUsingSym;
                    gint32 iUsingOffset = -1;
                    eMatch = ResolvePathInScope( ost, vecNames,
                        uStart, pNsScope,
                        pUsingSym, iUsingOffset, eKind );
                    if( eMatch == refMatchFull )
                    {
                        pSym = pUsingSym;
                        iOffset = iUsingOffset;
                        return 0;
                    }
                    if( eMatch == refMatchPartial )
                    {
                        pSym = pUsingSym;
                        iOffset = iUsingOffset;
                        return -ENOENT;
                    }
                }
            }
        }

        pScope = pScope->m_pParent;
    }

    return -ENOENT;
}

gint32 ResolveSymbolicRef(
    CStParseContext* pCtx,
    const std::string& strName,
    SymPtr& pSym, gint32& iOffset,
    CStScope* pCurScope,
    enumSymKind eKind )
{
    pSym.Clear();
    iOffset = -1;
    if( pCtx == nullptr || strName.empty() )
        return -EINVAL;

    std::vector< std::string > vecNames =
        pCtx->m_oSymTab.BreakdownQualified( strName );
    if( vecNames.empty() )
        return -EINVAL;

    return ResolveSymbolicRef( pCtx, vecNames,
        pSym, iOffset, pCurScope, eKind );
}

bool IsCompositeType( gint32 iType )
{
    static gint32 arrTypes[] = {
        stparser::RuleSubrange_type_decl,
        stparser::RuleEnum_type_decl,
        stparser::RuleNamedval_type_decl,
        stparser::RuleString_type_decl,
        stparser::TOK_STRUCT,
        stparser::TOK_CLASS,
        stparser::TOK_INTERFACE,
        stparser::TOK_FUNCTION,
        stparser::TOK_FUNCTION_BLOCK,
        stparser::TOK_PROGRAM,
        stparser::TOK_PROPERTY,
        stparser::TOK_RESOURCE,
        stparser::TOK_TASK,
        stparser::TOK_METHOD,
    };
    constexpr size_t iSize =
        sizeof( arrTypes )/sizeof( gint32 );
    for( size_t i = 0; i < iSize; i++ )
    {
        if( iType == arrTypes[ i ] )
            return true;
    }
    return false;
}

bool IsElementaryType( gint32 iType )
{
    return CStParser::IsElementaryType( iType );
}

bool IsDirectType( gint32 iType )
{
    if( IsElementaryType( iType ) ||
        IsCompositeType( iType ) )
        return true;
    return false;
}

bool IsRefType( gint32 iType )
{ return iType == stparser::TOK_REF_TO; }

bool IsRefType( CObjBase* pObj )
{
    if( pObj == nullptr )
        return false;
    return pObj->GetClsid() ==
        clsid( CStRefTypeDeclNode );
}

bool IsArrayType( gint32 iType )
{ return iType == stparser::TOK_ARRAY; }

bool IsArrayType( CObjBase* pObj )
{
    if( pObj == nullptr )
        return false;
    return pObj->GetClsid() ==
        clsid( CStArrayTypeDeclNode );
}

bool IsDerivedType( gint32 iType )
{
    return iType ==
        stparser::RuleDerived_type_access;
}

bool IsStringType( gint32 iType )
{
    return CStParser::IsStringType( iType );
}

gint32 ResolveTypeToDirectType(
    CStParseContext* pCtx,
    const std::vector<std::string>& vecNames,
    enumSymKind eKind,
    CStScope* pTopScope,
    SymPtr& pSym, gint32& iType,
    ObjPtr& pDirectType )
{
    gint32 ret = 0;
    if( pCtx == nullptr || vecNames.empty() )
        return -EINVAL;
    if( pTopScope == nullptr )
    {
        pTopScope =
            pCtx->m_oSymTab.GetCurrentScope();
    }
    pSym.Clear();

    do{
        SymPtr pCurSym;
        iType = -1;

        ret = ResolveTypeRef( pCtx,
            vecNames, eKind, pTopScope, pCurSym );

        if( ERROR( ret ) )
            break;

LBL_RESOLVE_SYMBOL:
        auto& hNode = pCurSym->m_hDeclNode;
        auto pNode = GetStObj( hNode );

        if( pNode.IsEmpty() )
        {
            ret = -ENOENT;
            break;
        }
        CStTypeDeclNode* ptd = pNode;
        if( ptd == nullptr )
        {
            ret = -EFAULT;
            break;
        }
        
        if( pSym.IsEmpty() )
            pSym = pCurSym;

        // the node is on the resolving stack. Its
        // identity is already known, so a reference to
        // it (a REF_TO, which adds no inline storage)
        // is satisfied; a by-value use is caught by
        // the caller's state guard
        if( ptd->GetTypeState() ==
            CStTypeDeclNode::tsInProgress )
        {
            if( IsArrayType( ptd ) ||
                IsArrayType( ptd->m_iTypeId ) )
            {
                iType = stparser::TOK_ARRAY;
                pDirectType = pNode;
                break;
            }
            if( ptd->m_iDirectType != -1 )
            {
                iType = ptd->m_iDirectType;
                pDirectType = pNode;
                break;
            }
            ret = -ENOENT;
            break;
        }

        // declared from a direct type
        if( ptd->IsSymbolResolved() )
        {
            // an array is its own direct type. An
            // alias of an array keeps m_iTypeId ==
            // RuleDerived_type_access (it is an array,
            // but not declared directly), which the
            // code generator needs to emit a type
            // alias rather than an array declaration
            if( IsRefType( ptd ) )
            {
                 iType = stparser::TOK_REF_TO;
                 pDirectType = pNode;
                 break;
            }
            else if( ptd->GetClsid() ==
                clsid( CStArrayTypeDeclNode ) )
            {
                iType = ptd->m_iTypeId;
                pDirectType = pNode;
                break;
            }

            iType = ptd->m_iDirectType;
            if( ptd->m_iTypeId ==
                ptd->m_iDirectType )
                pDirectType = pNode;
            else
                pDirectType =
                    GetStObj( ptd->m_hDirectType );
            break;
        }

        ret = 0;
        if( IsRefType( ptd ) ||
            IsRefType( ptd->m_iTypeId ) )
        {
            iType = stparser::TOK_REF_TO;
            pDirectType = pNode;
            break;
        }
        else if( IsArrayType( ptd ) ||
            IsArrayType( ptd->m_iTypeId ) )
        {
            iType = ptd->m_iTypeId;
            pDirectType = pNode;
            break;
        }
        else if( IsDerivedType( ptd->m_iTypeId ) &&
            ptd->m_oTypeRef.second != nullptr )
        {
            // declared from a derived type W/O direct
            // type initialization
            pCurSym = ptd->m_oTypeRef.second;
            goto LBL_RESOLVE_SYMBOL;
        }

        if( iType != -1 )
            break;

        ret = -ENOENT;
        break;

    }while( 0 );
    return ret;
}

namespace type_decl
{

gint32 ResolveInplaceTypeRef( void* pctx,
    const stdstr& strName, ObjPtr& pTarget,
    enumSymKind eKind )
{
    pTarget.Clear();
    if( pctx == nullptr || strName.empty() )
        return -ENOENT;

    auto pCtx = reinterpret_cast
        < CStParseContext* >( pctx );
    std::vector< stdstr > vecComps =
        pCtx->m_oSymTab.BreakdownQualified( strName );
    if( vecComps.empty() )
        return -EINVAL;

    SymPtr pSym;
    gint32 ret = ResolveTypeRef( pCtx, vecComps,
        eKind, pCtx->m_oSymTab.GetCurrentScope(),
        pSym );
    if( ERROR( ret ) )
        return ret;
    if( pSym.IsEmpty() ||
        pSym->m_hDeclNode == INVALID_HANDLE )
        return -ENOENT;

    // an unnamed in-place declaration shares the
    // declared type's node.  An ambiguous node is a
    // placeholder for a declaration still being
    // resolved and will be replaced by a concrete
    // node, so report a retryable miss instead and let
    // the caller build its own placeholder
    ObjPtr pAst = GetStObj( pSym->m_hDeclNode );
    pTarget = pAst;
    if( pAst->GetClsid() ==
         clsid( CStAmbiguousTypeDeclNode ) )
        return -ENOENT;

    return 0;
}

}  // namespace type_decl

gint32 ReplaceAmbiguousNode(
    CStParseContext* pCtx,
    CStAmbiguousTypeDeclNode* patd,
    gint32 iDirectType,
    ObjPtr& pNode )
{
    gint32 ret = 0;
    if( pCtx == nullptr || patd == nullptr )
        return -EINVAL;
    do{
        EnumClsid iClsid = clsid( Invalid );
        if( IsElementaryType( iDirectType ) )
        {
            iClsid = clsid( CStSimpleTypeDeclNode);
        }
        else if( iDirectType ==
            stparser::RuleSubrange_type_decl )
        {
            iClsid = clsid( CStSubrangeTypeDeclNode );
        }
        else if( iDirectType ==
            stparser::RuleEnum_type_decl )
        {
            iClsid = clsid( CStEnumTypeDeclNode );
        }
        else if( iDirectType == stparser::TOK_STRUCT )
        {
            iClsid = clsid( CStStructTypeDeclNode );
        }
        else if( IsArrayType( iDirectType ) )
        {
            iClsid = clsid( CStArrayTypeDeclNode );
        }
        else if( iDirectType ==
            stparser::TOK_STRING_TYPE ) 
        {
            iClsid = clsid( CStStringTypeDeclNode );
        }
        else if( iDirectType ==
            stparser::RuleNamedval_type_decl ) 
        {
            iClsid = clsid( CStNamedvalTypeDeclNode );
        }
        else if( IsRefType( iDirectType ) ) 
        {
            iClsid = clsid( CStRefTypeDeclNode );
        }
        else
        {
            ret = -EINVAL;
            break;
        }

        pNode.NewObj( iClsid );
        auto ptd = ( CStTypeDeclNode* )pNode;
        ptd->ReplaceAmbiguousNode( patd );
        UpdateStObj( pNode );
        // ptd->m_pDtd.Clear();

    }while( 0 );
    return ret;
}

gint32 ResolveTypeDecl(
    ObjPtr& pObj,
    void* pctx )
{
    gint32 ret = 0;
    do{
        CStTypeDeclNode* ptd = pObj;
        if( ptd == nullptr || pctx == nullptr )
        {
            ret = -EINVAL;
            break;
        }
        auto func =
        ([]( ObjPtr& pObj, void* pctx )->gint32
        {
            CStTypeDeclNode* ptd = pObj;             
            if( !ptd )
                return -EINVAL;

            if( ptd->IsSymbolResolved() )
                return 0;

            gint32 ret = 0;
            auto pdtd =
                ( CStDataTypeDeclNode* )ptd->m_pDtd;

            // The first attempt happens while the
            // TYPE block is still being parsed,
            // so its USING list is already pushed
            // by the grammar (m_bPushed).  A
            // retry runs after END_TYPE and has
            // to push it again.
            bool bPushedHere = false;
            if( pdtd && !pdtd->m_bPushed &&
                pdtd->m_pScope != nullptr &&
                !pdtd->m_vecUsings.empty() )
            {
                pdtd->m_pScope->PushUsingArr(
                    pdtd->m_vecUsings );
                bPushedHere = true;
            }

            constexpr auto iKind = symDataType;
            ret = ptd->ResolveSymbol( pctx, iKind );

            if( SUCCEEDED( ret ) && ptd->GetClsid() ==
                clsid( CStAmbiguousTypeDeclNode ) )
            {
                ObjPtr pNewNode;
                auto pCtx = reinterpret_cast
                    < CStParseContext* >( pctx );
                ret = ReplaceAmbiguousNode( pCtx,
                    pObj, ptd->m_iDirectType,
                    pNewNode );
                if( SUCCEEDED( ret ) )
                {
                    pObj = pNewNode;
                    // the ambiguous node only resolved
                    // the type reference; the concrete
                    // node still has to resolve its
                    // initializer, the array bounds,
                    // the member types, etc.
                    CStTypeDeclNode* pNew = pObj;
                    if( pNew != nullptr )
                        ret = pNew->ResolveSymbol(
                            pctx, symDataType );
                }
            }
            if( bPushedHere )
                pdtd->m_pScope->PopUsingArr();

            return ret;
        });
        ret = func( pObj, pctx );
        if( ret == -ENOENT )
        {
            // a forward reference: retry after the
            // parse.  Read the node back from pObj:
            // the closure may have replaced it, and
            // the old node may be gone.
            auto pCtx = reinterpret_cast
                < CStParseContext* >( pctx );
            auto& ost = pCtx->m_oSymTab;
            CStTypeDeclNode* pCur = pObj;
            auto pSym = ( pCur != nullptr ?
                pCur->m_pSymbol : nullptr );
            ost.AddUnsolved( pObj, func, pSym );
            ret = -EAGAIN;
        }
        else if( ERROR( ret ) )
        {
            // a permanent failure, e.g. a cyclic type
            // declaration: report it and do not queue it for
            // another attempt
            auto pCtx = reinterpret_cast
                < CStParseContext* >( pctx );
            CStTypeDeclNode* pCur = pObj;
            auto pSym = ( pCur != nullptr ?
                pCur->m_pSymbol : nullptr );
            antlr4::Token* pTok = nullptr;
            stdstr strName;
            if( pSym != nullptr )
            {
                pTok = pSym->m_pStart;
                strName = pSym->m_strName;
            }
            pCtx->LogError( pTok,
                "Invalid or cyclic type declaration "
                "'%s'(%d).", strName.c_str(), ret );
        }

    }while( 0 );
    return ret;
}

CStParseContext* GetParseContext()
{ return g_pParseCtx; }

ObjPtr CStParseContext::GetObject( HANDLE hObj )
{
    if( hObj == INVALID_HANDLE )
        return ObjPtr();

    auto pCtx = GetParseContext();
    if( pCtx == nullptr )
        return ObjPtr();

    auto& objMap = pCtx->m_mapObjs;
    auto itr = objMap.find( hObj );
    if( itr == objMap.end() )
        return ObjPtr();
    return itr->second;
}

HANDLE g_hStart = 0xFB3D7A27;
HANDLE NewHandle()
{ return ++g_hStart; }

ObjPtr GetStObj( HANDLE hObj )
{
    auto pCtx = GetParseContext();
    if( pCtx )
        return pCtx->GetObject( hObj );
    return ObjPtr();
}

gint32 RegStObj( HANDLE hKey, ObjPtr pObj )
{
    auto pCtx = GetParseContext();
    if( pCtx )
        return pCtx->RegisterObject( hKey, pObj );
    return -EFAULT;
}

gint32 RegStObj( ObjPtr pObj )
{
    auto pCtx = GetParseContext();
    if( pCtx )
    {
        CStAstNodeBase* pNode = pObj;
        HANDLE hKey = pNode->GetHandle();
        if( hKey == INVALID_HANDLE )
        {
            hKey = NewHandle();
            gint32 ret = pCtx->RegisterObject(
                hKey, pObj );
            if( ERROR( ret ) )
                return ret;
        }
        else if( pObj->GetClsid() == 
            GetStObj( hKey )->GetClsid() )
            return STATUS_SUCCESS;
        return -EEXIST;
    }
    return -EFAULT;
}

gint32 UpdateStObj( ObjPtr pObj )
{
    CStAstNodeBase* pNode = pObj;
    if( pNode == nullptr )
        return -EINVAL;
    return RegStObj(
        pNode->GetHandle(), pNode );
}

HANDLE GetStHandle( ObjPtr pObj )
{
    CStAstNodeBase* pNode = pObj;
    if( pNode == nullptr )
        return INVALID_HANDLE;
    return pNode->GetHandle();
}

}
